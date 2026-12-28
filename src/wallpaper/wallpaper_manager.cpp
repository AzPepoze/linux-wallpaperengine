#include "wallpaper/wallpaper_manager.h"

#include <cjson/cJSON.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <string_view>
#include <utility>

#include "app/control/control_server.h"
#include "app/package_extractor.h"
#include "shared/assets/shared_assets.h"
#include "shared/core/logger.h"
#include "shared/core/task_pool.h"
#include "shared/core/user_message.h"
#include "shared/graphics/backend/surface.h"
#include "wallpaper/2d/camera/parallax.h"
#include "wallpaper/2d/effects/effect_parser.h"
#include "wallpaper/2d/layers/image/image_layer.h"
#include "wallpaper/2d/layers/particle/particle_layer.h"
#include "wallpaper/2d/layers/particle/particle_parser.h"
#include "wallpaper/2d/layers/sound/sound_layer.h"
#include "wallpaper/2d/layers/text/text_layer.h"
#include "wallpaper/2d/parser/scene_parser.h"
#include "wallpaper/2d/scene_2d_wallpaper.h"
#include "wallpaper/2d/script/scene_scripts.h"
#include "wallpaper/2d/script/script_engine.h"
#include "wallpaper/2d/tree/scene_tree.h"
#include "wallpaper/live_fields.h"
#include "wallpaper/prepared_load.h"
#include "wallpaper/project_info.h"
#include "wallpaper/transition/transition_audio.h"
#include "wallpaper/user_properties.h"
#include "wallpaper/video/video_wallpaper.h"
#include "wallpaper/web/web_wallpaper.h"
#include "wallpaper/wallpaper_loader.h"

namespace {
std::string prepareReplacementRoot(const SwitchRequest& request) {
    if (isVideoFile(request.path.c_str())) return request.path;
    const bool package_file = request.is_pkg || isPackageFile(request.path);
    const std::string package_path = package_file ? request.path : contentRoot(request.path) + "/scene.pkg";
    std::error_code error;
    if (std::filesystem::is_regular_file(package_path, error) && vfs::mount(package_path.c_str())) {
        if (vfs::exists("pkg:/scene.json")) return vfs::kRoot;
        vfs::unmount();
    }
    return prepareAssetRoot({request.path, package_file});
}

// Keeps the preset folder on the info so its values reach the base scene.
void attachPreset(ProjectInfo& info, const std::string& source_path) {
    if (!presetBaseRoot(source_path).empty()) info.preset_root = source_path;
}

TaskPool& preparationPool() {
    // A separate serial queue stops rapid requests from exhausting the general pool.
    static TaskPool pool(1);
    return pool;
}

bool isSameWallpaper(const WallpaperInstance& active, const SwitchRequest& request) {
    if (request.path.empty() || request.is_pkg != active.state.is_pkg) return false;
    return std::filesystem::path(active.state.source_path).lexically_normal() ==
           std::filesystem::path(request.path).lexically_normal();
}

Layer* findLayer(const EngineContext& ctx, uint32_t object_id) {
    for (Layer* layer : ctx.scene.layers) {
        if (layer->scene_object_id == object_id) return layer;
    }
    return nullptr;
}

using LiveEdits = std::vector<std::function<void()>>;

// Text color is baked into the text texture, so only image layers take alpha and color live.
ImageLayer* liveImageLayer(Layer* layer) {
    if (dynamic_cast<TextLayer*>(layer)) return nullptr;
    return dynamic_cast<ImageLayer*>(layer);
}

SceneTreeNode* treeNodeOf(EngineContext& ctx, uint32_t object_id) {
    return ctx.scene.scene_tree ? ctx.scene.scene_tree->find(object_id) : nullptr;
}

bool animated(const wallpaper_engine::SceneObjectDocument& object, std::string_view property) {
    return std::any_of(object.animations.begin(), object.animations.end(),
                       [property](const auto& animation) { return animation.property == property; });
}

// A script or timeline rewrites a field every frame, so a stored value would not stick.
bool scriptOwns(const wallpaper_engine::SceneObjectDocument& object, std::string_view field) {
    if (field == "visible") return !object.visible_script.empty();
    if (field == "scale") return !object.node.scale_script.empty() || animated(object, "scale");
    if (field == "origin") return !object.node.origin_script.empty() || animated(object, "origin");
    if (field == "angles") return !object.node.angles_script.empty() || animated(object, "angles");
    if (field == "alpha")
        return !object.image.alpha_script.empty() || !object.image.alpha_keys.empty() || animated(object, "alpha");
    if (field == "color") return !object.image.color_script.empty() || animated(object, "color");
    return false;
}

// The object JSON without the fields a live edit may change, so any other difference still means a rebuild.
// Script property values and a camera path's zoom are updated in place, so they are left out too.
std::string jsonWithoutLiveFields(const std::string& json, bool image, bool camera_path) {
    std::string without_fields = image ? jsonWithout(json, {"visible", "scale", "alpha", "color"})
                                       : jsonWithout(json, {"visible", "scale"});
    if (camera_path) without_fields = jsonWithout(without_fields, {"zoom"});
    return jsonWithoutScriptProperties(without_fields);
}

// A node's origin and angles are read from the scene tree every frame, unless a script or timeline drives them.
bool nodeTransformIsLive(const wallpaper_engine::SceneObjectDocument& object) {
    return !scriptOwns(object, "origin") && !scriptOwns(object, "angles");
}

// Which settings of one object can change in place, decided by the layer it was built into.
struct LiveKeys {
    bool image = false;      // visible, scale, alpha and color of an image layer
    bool transform = false;  // origin and angles, read from the scene tree
    bool sound = false;      // volume and mute
    bool text = false;       // text, alpha and color of a text layer
    bool particle = false;   // instance overrides of a particle layer
};

// The object JSON to compare, leaving out the settings that change in place.
std::string comparableObject(const wallpaper_engine::SceneObjectDocument& object, const LiveKeys& live) {
    std::string json = jsonWithoutEffectConstants(jsonWithoutLiveFields(object.raw_json, live.image, object.camera_path));
    if (live.sound) json = jsonWithout(json, {"volume", "mute"});
    if (live.text) json = jsonWithout(json, {"text", "alpha", "color"});
    if (live.particle) json = jsonWithoutInstanceOverrides(json);
    if (live.transform) json = jsonWithout(json, {"origin", "angles"});
    return json;
}

// Logs why an object forces a rebuild and returns false, so the caller can stop planning.
bool rebuildFor(const wallpaper_engine::SceneObjectDocument& object, std::string_view field) {
    LOG_TAG_I("WALLPAPER_MGR", "'%s' changed %.*s; rebuilding the scene", object.name.c_str(), (int)field.size(),
              field.data());
    return false;
}

// A property script bound through ScriptBindings, addressed the way ScriptBindings::add registers it.
struct PropertyScript {
    BoundProperty property;
    int effect_index;
    std::string script;
    std::string properties_json;
};

std::vector<PropertyScript> boundScripts(const wallpaper_engine::SceneObjectDocument& object) {
    std::vector<PropertyScript> scripts = {
        {BoundProperty::Origin, -1, object.node.origin_script.script, object.node.origin_script.properties_json},
        {BoundProperty::Scale, -1, object.node.scale_script.script, object.node.scale_script.properties_json},
        {BoundProperty::Angles, -1, object.node.angles_script.script, object.node.angles_script.properties_json},
        {BoundProperty::Visible, -1, object.visible_script.script, object.visible_script.properties_json},
        {BoundProperty::Color, -1, object.image.color_script.script, object.image.color_script.properties_json},
        {BoundProperty::Size, -1, object.image.size_script.script, object.image.size_script.properties_json},
        {BoundProperty::Text, -1, object.text.script, object.text.script_properties_json},
    };
    for (size_t i = 0; i < object.effects.size(); ++i) {
        const wallpaper_engine::ScriptedValue& visible = object.effects[i].visible_script;
        scripts.push_back({BoundProperty::EffectVisible, (int)i, visible.script, visible.properties_json});
    }
    return scripts;
}

// Queues the script value updates for one object. False when a script changed in a way that needs a rebuild.
bool planScriptProperties(EngineContext& ctx, uint32_t id, const wallpaper_engine::SceneObjectDocument& old_object,
                          const wallpaper_engine::SceneObjectDocument& new_object, LiveEdits& edits) {
    // Alpha and effect-constant scripts are not bound through ScriptBindings yet, so they still rebuild.
    if (old_object.image.alpha_script_properties_json != new_object.image.alpha_script_properties_json) return false;
    if (old_object.effects.size() != new_object.effects.size()) return false;
    for (size_t i = 0; i < old_object.effects.size(); ++i) {
        const auto& old_constants = old_object.effects[i].constant_scripts;
        const auto& new_constants = new_object.effects[i].constant_scripts;
        if (old_constants.size() != new_constants.size()) return false;
        for (size_t j = 0; j < old_constants.size(); ++j) {
            if (old_constants[j].script.script != new_constants[j].script.script ||
                old_constants[j].script.properties_json != new_constants[j].script.properties_json)
                return false;
        }
    }

    const std::vector<PropertyScript> before = boundScripts(old_object);
    const std::vector<PropertyScript> after = boundScripts(new_object);
    for (size_t i = 0; i < before.size(); ++i) {
        if (before[i].script != after[i].script) return false;
        if (before[i].properties_json == after[i].properties_json) continue;
        if (!ctx.scene.scripts || !ctx.scene.scripts->hasBinding(id, after[i].property, after[i].effect_index))
            return false;
        edits.push_back([&ctx, id, script = after[i]] {
            ctx.scene.scripts->updateProperties(id, script.property, script.properties_json, script.effect_index);
        });
    }
    return true;
}

// The constant values of each pass in an effect instance, read the same way the effect loader reads them.
using PassConstants = std::vector<std::map<std::string, std::vector<float>>>;

PassConstants passConstants(const std::string& instance_json) {
    PassConstants passes;
    cJSON* root = cJSON_Parse(instance_json.c_str());
    const cJSON* list = root ? cJSON_GetObjectItemCaseSensitive(root, "passes") : nullptr;
    if (!cJSON_IsArray(list)) {
        cJSON_Delete(root);
        return passes;
    }
    const cJSON* pass = nullptr;
    cJSON_ArrayForEach(pass, list) {
        std::map<std::string, std::vector<float>> values;
        EffectParser::readUniformValues(pass, values);
        passes.push_back(std::move(values));
    }
    cJSON_Delete(root);
    return passes;
}

// Scripted or animated constants are rewritten every frame, so a stored value would not stick.
bool constantIsScripted(const wallpaper_engine::EffectInstanceDocument& effect, const std::string& name) {
    return std::any_of(effect.constant_scripts.begin(), effect.constant_scripts.end(),
                       [&name](const auto& constant) { return constant.name == name; });
}

// Queues the effect constant updates for one object. False when an effect changed in a way that needs a rebuild.
bool planEffectConstants(EngineContext& ctx, uint32_t id, const wallpaper_engine::SceneObjectDocument& old_object,
                         const wallpaper_engine::SceneObjectDocument& new_object, LiveEdits& edits) {
    for (size_t i = 0; i < old_object.effects.size(); ++i) {
        const wallpaper_engine::EffectInstanceDocument& before = old_object.effects[i];
        const wallpaper_engine::EffectInstanceDocument& after = new_object.effects[i];
        if (before.file != after.file || before.name != after.name) return false;
        if (jsonWithoutPassConstants(before.instance_config_json) != jsonWithoutPassConstants(after.instance_config_json))
            return false;

        const Layer* layer = findLayer(ctx, id);
        if (!layer || i >= layer->effects.size()) return false;
        const PassConstants old_passes = passConstants(before.instance_config_json);
        const PassConstants new_passes = passConstants(after.instance_config_json);
        if (old_passes.size() != new_passes.size() || new_passes.size() != layer->effects[i]->passes.size())
            return false;

        for (size_t p = 0; p < new_passes.size(); ++p) {
            if (old_passes[p].size() != new_passes[p].size()) return false;
            for (const auto& [name, values] : new_passes[p]) {
                const auto found = old_passes[p].find(name);
                if (found == old_passes[p].end()) return false;
                if (found->second == values) continue;
                const ShaderPass* pass = layer->effects[i]->passes[p];
                if (!pass || !pass->materialConstant(name) || constantIsScripted(after, name)) return false;
                edits.push_back([&ctx, id, i, p, name, values] {
                    Layer* live = findLayer(ctx, id);
                    if (live && i < live->effects.size() && p < live->effects[i]->passes.size())
                        live->effects[i]->passes[p]->setMaterialConstant(name, values);
                });
            }
        }
    }
    return true;
}

bool sameInstanceOverrides(const wallpaper_engine::ParticleObjectDocument& a,
                           const wallpaper_engine::ParticleObjectDocument& b) {
    return a.override_alpha == b.override_alpha && a.override_rate == b.override_rate &&
           a.override_size == b.override_size && a.override_count == b.override_count &&
           a.override_speed == b.override_speed && a.override_lifetime == b.override_lifetime &&
           a.has_override_color == b.has_override_color && a.override_color == b.override_color &&
           a.override_color_is_legacy == b.override_color_is_legacy;
}

// Queues the sound, text and particle setting changes that have live setters. False when one needs a rebuild.
bool planLayerProperties(EngineContext& ctx, uint32_t id, const wallpaper_engine::SceneObjectDocument& old_object,
                         const wallpaper_engine::SceneObjectDocument& new_object, const LiveKeys& live,
                         LiveEdits& edits) {
    if (live.sound) {
        if (old_object.sound.volume != new_object.sound.volume)
            edits.push_back([&ctx, id, volume = new_object.sound.volume] {
                if (auto* sound = dynamic_cast<SoundLayer*>(findLayer(ctx, id))) sound->setVolume(volume);
            });
        if (old_object.sound.mute != new_object.sound.mute)
            edits.push_back([&ctx, id, muted = new_object.sound.mute] {
                if (auto* sound = dynamic_cast<SoundLayer*>(findLayer(ctx, id))) sound->setMuted(muted);
            });
    }

    if (live.text) {
        const wallpaper_engine::TextObjectDocument& before = old_object.text;
        const wallpaper_engine::TextObjectDocument& after = new_object.text;
        if (before.alpha != after.alpha)
            edits.push_back([&ctx, id, alpha = (double)after.alpha] {
                if (auto* text = dynamic_cast<TextLayer*>(findLayer(ctx, id))) text->propertySetNumber("alpha", alpha);
            });
        // A script drives the text every frame, so its static text is not used.
        if (before.text != after.text) {
            if (!after.script.empty()) return false;
            edits.push_back([&ctx, id, text = after.text] {
                if (auto* layer = dynamic_cast<TextLayer*>(findLayer(ctx, id))) layer->propertySetString("text", text);
            });
        }
        if (before.color != after.color) {
            const std::array<double, 3> color = {after.color[0], after.color[1], after.color[2]};
            edits.push_back([&ctx, id, color] {
                if (auto* text = dynamic_cast<TextLayer*>(findLayer(ctx, id))) text->propertySetVector("color", color.data());
            });
        }
    }

    if (live.particle && !sameInstanceOverrides(old_object.particle, new_object.particle)) {
        edits.push_back([&ctx, id, config = ParticleParser::parseObject(new_object)] {
            auto* particle = dynamic_cast<ParticleLayer*>(findLayer(ctx, id));
            if (particle && particle->ps) particle->ps->applyInstanceOverrides(config);
        });
    }
    return true;
}

// Collects the edits that bring one object up to date. False when the object needs a rebuild.
bool planObjectEdits(EngineContext& ctx, const wallpaper_engine::SceneObjectDocument& old_object,
                     const wallpaper_engine::SceneObjectDocument& new_object, LiveEdits& edits) {
    const uint32_t id = new_object.node.id;
    Layer* layer = findLayer(ctx, id);
    ImageLayer* image = liveImageLayer(layer);
    const bool image_layer = image != nullptr;
    if (!planScriptProperties(ctx, id, old_object, new_object, edits))
        return rebuildFor(new_object, "a script that cannot update live");
    if (!planEffectConstants(ctx, id, old_object, new_object, edits))
        return rebuildFor(new_object, "an effect that cannot update live");
    if (old_object.camera_path != new_object.camera_path) return rebuildFor(new_object, "a camera path");
    if (new_object.camera_path && old_object.camera_zoom != new_object.camera_zoom)
        edits.push_back([&ctx, zoom = new_object.camera_zoom] { ctx.scene.camera.zoom_scale = zoom; });
    LiveKeys live;
    live.image = image_layer;
    live.transform = nodeTransformIsLive(old_object) && nodeTransformIsLive(new_object);
    live.sound = dynamic_cast<SoundLayer*>(layer) != nullptr;
    live.text = dynamic_cast<TextLayer*>(layer) != nullptr;
    live.particle = dynamic_cast<ParticleLayer*>(layer) != nullptr;
    if (!planLayerProperties(ctx, id, old_object, new_object, live, edits))
        return rebuildFor(new_object, "a layer setting that cannot update live");
    if (comparableObject(old_object, live) != comparableObject(new_object, live))
        return rebuildFor(new_object, "a field that is not live");

    if (old_object.visible != new_object.visible) {
        if (scriptOwns(new_object, "visible")) return rebuildFor(new_object, "visible");
        SceneTreeNode* node = treeNodeOf(ctx, id);
        if (layer)
            edits.push_back([layer, visible = new_object.visible] { layer->setVisible(visible); });
        else if (node)
            edits.push_back([node, visible = new_object.visible] { node->visible = visible; });
        else
            return rebuildFor(new_object, "visible");
    }

    if (old_object.node.scale != new_object.node.scale) {
        SceneTreeNode* node = treeNodeOf(ctx, id);
        if (!node || scriptOwns(new_object, "scale")) return rebuildFor(new_object, "scale");
        edits.push_back([node, scale = new_object.node.scale] { node->scale = scale; });
    }

    if (old_object.node.origin != new_object.node.origin) {
        SceneTreeNode* node = treeNodeOf(ctx, id);
        if (!node || scriptOwns(new_object, "origin")) return rebuildFor(new_object, "origin");
        edits.push_back([node, origin = new_object.node.origin] { node->origin = origin; });
    }

    if (old_object.node.angles != new_object.node.angles) {
        SceneTreeNode* node = treeNodeOf(ctx, id);
        if (!node || scriptOwns(new_object, "angles")) return rebuildFor(new_object, "angles");
        edits.push_back([node, angles = new_object.node.angles] { node->angles = angles; });
    }

    if (old_object.image.alpha != new_object.image.alpha) {
        if (!image || scriptOwns(new_object, "alpha")) return rebuildFor(new_object, "alpha");
        edits.push_back([image, alpha = new_object.image.alpha] { image->setBaseAlpha(alpha); });
    }

    if (old_object.image.color != new_object.image.color) {
        if (!image || scriptOwns(new_object, "color")) return rebuildFor(new_object, "color");
        edits.push_back([image, color = new_object.image.color] {
            for (int i = 0; i < 3; ++i) image->tint[i] = color[i];
        });
    }
    return true;
}

// Maps a scaling request text to the scene mode; false for an empty or unknown text, which keeps the current mode.
bool scalingModeFromText(const std::string& text, scaling_mode_t& out) {
    if (text == "fit") {
        out = SCALING_FIT;
    } else if (text == "stretch") {
        out = SCALING_STRETCH;
    } else if (text == "default" || text == "fill") {
        out = SCALING_COVER;
    } else {
        return false;
    }
    return true;
}

bool sameParallax(const wallpaper_engine::SceneGeneralDocument& a, const wallpaper_engine::SceneGeneralDocument& b) {
    return a.camera_parallax_enabled == b.camera_parallax_enabled &&
           a.camera_parallax_amount == b.camera_parallax_amount && a.camera_parallax_delay == b.camera_parallax_delay &&
           a.camera_parallax_mouse_influence == b.camera_parallax_mouse_influence;
}

// Applies a changed camera parallax in place. Script edits live in ctx.parallax, so they are not reset here.
void applyParallaxChange(EngineContext& ctx, const wallpaper_engine::SceneGeneralDocument& fresh) {
    wallpaper_engine::SceneGeneralDocument& current = ctx.scene.general;
    if (sameParallax(current, fresh)) return;
    current.camera_parallax_enabled = fresh.camera_parallax_enabled;
    current.camera_parallax_amount = fresh.camera_parallax_amount;
    current.camera_parallax_delay = fresh.camera_parallax_delay;
    current.camera_parallax_mouse_influence = fresh.camera_parallax_mouse_influence;
    applyParallaxScene(ctx, current);
}

// Copies the live general settings from the fresh parse. Shake and clear color are copied at load, so they are set here too.
void applyGeneralChange(EngineContext& ctx, const wallpaper_engine::SceneGeneralDocument& fresh) {
    wallpaper_engine::SceneGeneralDocument& general = ctx.scene.general;
    general.camera_shake_enabled = fresh.camera_shake_enabled;
    general.camera_shake_amplitude = fresh.camera_shake_amplitude;
    general.camera_shake_speed = fresh.camera_shake_speed;
    general.camera_shake_roughness = fresh.camera_shake_roughness;
    ctx.shake.enabled = fresh.camera_shake_enabled;
    ctx.shake.amplitude = fresh.camera_shake_amplitude;
    ctx.shake.speed = fresh.camera_shake_speed;
    ctx.shake.roughness = fresh.camera_shake_roughness;
    general.bloom.strength = fresh.bloom.strength;
    general.bloom.threshold = fresh.bloom.threshold;
    general.ambient_color = fresh.ambient_color;
    general.skylight_color = fresh.skylight_color;
    general.zoom = fresh.zoom;
    general.clear_color = fresh.clear_color;
    if (general.has_clear_color && general.clear_enabled) {
        ctx.pass_action.colors[0].clear_value = {general.clear_color[0], general.clear_color[1], general.clear_color[2],
                                                 general.clear_color[3]};
    }
    general.raw_json = fresh.raw_json;
}

// Plans every live edit for the fresh scene. Nothing is applied until the whole plan succeeds.
bool planSceneEdits(EngineContext& ctx, const wallpaper_engine::SceneDocument& fresh, LiveEdits& edits) {
    if (fresh.objects.size() != ctx.scene.bound_objects.size()) {
        LOG_TAG_I("WALLPAPER_MGR", "Object count changed; rebuilding the scene");
        return false;
    }
    for (size_t i = 0; i < fresh.objects.size(); ++i) {
        const wallpaper_engine::SceneObjectDocument& old_object = ctx.scene.bound_objects[i];
        const wallpaper_engine::SceneObjectDocument& new_object = fresh.objects[i];
        if (old_object.node.id != new_object.node.id) return false;
        if (!planObjectEdits(ctx, old_object, new_object, edits)) return false;
    }
    // Zoom driven by a script is rewritten every frame, so only a script-free zoom can change in place.
    const bool zoom_live = ctx.scene.general.zoom_script.empty() && fresh.general.zoom_script.empty();
    if (jsonWithoutLiveGeneral(ctx.scene.general.raw_json, zoom_live) !=
        jsonWithoutLiveGeneral(fresh.general.raw_json, zoom_live)) {
        LOG_TAG_I("WALLPAPER_MGR", "A general setting that is not live changed; rebuilding the scene");
        return false;
    }
    if (ctx.scene.general.has_clear_color != fresh.general.has_clear_color) {
        LOG_TAG_I("WALLPAPER_MGR", "The clear color was added or removed; rebuilding the scene");
        return false;
    }
    return true;
}

// Re-resolves the scene's bindings for `properties` and applies the changes in place; false when a rebuild is needed.
bool applyBindingsInPlace(EngineContext& ctx, const UserProperties& properties) {
    const ProjectInfo info = ProjectInfo::detect(ctx.asset_root);
    wallpaper_engine::SceneDocument fresh;
    if (!wallpaper_engine::parseSceneFile(info.entry.c_str(), fresh, &properties)) return false;
    LiveEdits edits;
    if (!planSceneEdits(ctx, fresh, edits)) return false;
    for (const auto& edit : edits) edit();
    applyParallaxChange(ctx, fresh.general);
    applyGeneralChange(ctx, fresh.general);
    ctx.scene.bound_objects = std::move(fresh.objects);
    return true;
}

// Updates the live scene without reloading it; false when the change needs the scene rebuilt.
bool applyPropertiesInPlace(EngineContext& ctx, const std::vector<std::pair<std::string, std::string>>& changes) {
    if (!ctx.scene.scripts) return false;
    UserProperties next = ctx.user_properties;
    for (const auto& [key, value] : changes) next.setFromString(key, value);
    if (touchesBoundKey(ctx.scene.bound_user_keys, changes) && !applyBindingsInPlace(ctx, next)) {
        LOG_TAG_I("WALLPAPER_MGR", "Property change needs the scene rebuilt; reloading");
        return false;
    }
    ctx.user_properties = std::move(next);
    // Scripts see the new values through engine.userProperties and applyUserProperties on the next update.
    ctx.scene.scripts->setUserProperties(ctx.user_properties);
    LOG_TAG_I("WALLPAPER_MGR", "Applied %zu property change(s) in place", changes.size());
    return true;
}
}  // namespace

struct WallpaperManager::LoadJob : PreparedLoad {
    LoadJob() : PreparedLoad(std::future<bool>{}) {}
    SwitchRequest request;
    TransitionConfig config;
    ProjectInfo info;
    wallpaper_engine::SceneDocument document;
    std::unique_ptr<WallpaperInstance> instance;
    std::string error;
    bool held_snapshot = false;
    unsigned preparation_frames = 0;
    double max_frame_ms = 0.0;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point last_frame = started;
};

void WallpaperManager::applyTextureBounds(EngineContext& ctx) {
    texture_width_ = surface::width();
    texture_height_ = surface::height();
    downscale_ = ctx.downscale;
}

// Each wallpaper instance loads its own textures, so every instance gets the current texture settings.
void WallpaperManager::configureAssets(AssetManager& assets) const {
    assets.setDownscaleMethod(downscale_);
    assets.setOutputSize(texture_width_, texture_height_);
}

bool WallpaperManager::load(const std::string& scene_directory, EngineContext& ctx) {
    if (scene_directory.empty()) return false;

    ProjectInfo info = ProjectInfo::detect(scene_directory);
    attachPreset(info, ctx.wallpaper_path);
    if (!WallpaperLoader::canLoad(info)) return false;
    applyTextureBounds(ctx);

    // The outgoing wallpaper stays alive and playing until the transition ends.
    if (active_instance_) outgoing_instance_ = std::move(active_instance_);

    auto instance = std::make_unique<WallpaperInstance>();
    instance->package = vfs::currentPackage();
    instance->pass_action = ctx.pass_action;
    instance->audio_group = AudioEngine::instance().createGroup();
    LOG_TAG_I("WALLPAPER_MGR", "New instance audio group=%u for %s", (unsigned)instance->audio_group,
              scene_directory.c_str());
    if (shared_assets_) instance->assets.attachShared(shared_assets_);
    configureAssets(instance->assets);
    instance->state.wallpaper_path = scene_directory;
    instance->state.source_path = ctx.wallpaper_path;
    instance->state.is_pkg = ctx.is_pkg;
    // Copy the user's scaling into the new instance before activation replaces SceneState.
    instance->state.scene.scaling_mode = ctx.scene.scaling_mode;

    activateInstance(ctx, *instance, active_view_);
    // Incoming audio starts silent when a transition captured a frame; otherwise full volume.
    AudioEngine::instance().setGroupVolume(instance->audio_group, transition_.active() ? 0.0f : 1.0f);

    auto wallpaper = WallpaperLoader::load(info, ctx);
    if (!wallpaper) {
        AudioEngine::instance().destroyGroup(instance->audio_group);
        if (outgoing_instance_) {
            activateInstance(ctx, *outgoing_instance_, active_view_);
            active_instance_ = std::move(outgoing_instance_);
        } else {
            deactivateInstance(ctx, active_view_);
        }
        return false;
    }
    instance->wallpaper = std::move(wallpaper);
    active_instance_ = std::move(instance);
    const char* scaling = ctx.scene.scaling_mode == SCALING_COVER     ? "cover"
                          : ctx.scene.scaling_mode == SCALING_STRETCH ? "stretch"
                                                                      : "fit";
    LOG_TAG_I("OPTIONS", "Loaded wallpaper scaling: %s (scale=%.3f, offsets=%.1f, %.1f)", scaling,
              ctx.scene.render_scale, ctx.scene.offset_x, ctx.scene.offset_y);
    return true;
}

void WallpaperManager::destroyInstance(EngineContext& ctx, std::unique_ptr<WallpaperInstance>& instance) {
    if (!instance) return;
    // Make it the active view so its runtime cleanup tears down its own layers.
    activateInstance(ctx, *instance, active_view_);
    instance->wallpaper.reset();  // ~Wallpaper -> clear() -> Scene2DRuntime::cleanup()
    instance->assets.clearVideoTextures();
    AudioEngine::instance().destroyGroup(instance->audio_group);
    instance->audio_group = AudioEngine::kDefaultGroup;
    instance.reset();
    active_view_ = nullptr;  // it pointed into the destroyed instance
    if (active_instance_)
        activateInstance(ctx, *active_instance_, active_view_);
    else {
        ctx.asset_mgr = nullptr;
        ctx.audio_group = AudioEngine::kDefaultGroup;
        ctx.scene = {};
        vfs::bindPackage({});
        ScriptEngine::instance().setActiveScope(nullptr);
        ScriptEngine::instance().setCreationScope(nullptr);
    }
}

void WallpaperManager::update(float dt, EngineContext& ctx) {
    if (outgoing_instance_ && !transition_.active()) {
        if (fading_group_ != AudioEngine::kDefaultGroup) AudioEngine::instance().setGroupVolume(fading_group_, 0.0f);
        fading_group_ = AudioEngine::kDefaultGroup;
        auto retired = std::make_shared<LoadJob>();
        retired->cancel();
        retired->instance = std::move(outgoing_instance_);
        retired_jobs_.push_back(std::move(retired));
    }

    if (outgoing_instance_ && transition_.active() && !transition_.live()) tickOutgoingAudio(ctx, dt);

    // Shrunk textures were sized for the old output, so the wallpaper reloads to match.
    const bool output_changed = surface::width() != texture_width_ || surface::height() != texture_height_;
    if (output_changed && downscale::resizesPixels(downscale_) && active_instance_ && !pending_switch_ && !load_job_) {
        SwitchRequest reload;
        reload.path = ctx.wallpaper_path;
        reload.is_pkg = ctx.is_pkg;
        reload.properties = ctx.user_properties.toStrings();
        pending_switch_ = std::move(reload);
        // Record the size now, so a failed reload is not queued again every frame.
        texture_width_ = surface::width();
        texture_height_ = surface::height();
    }

    if (active_instance_ && active_instance_->wallpaper) active_instance_->wallpaper->update(dt, ctx);
}

bool WallpaperManager::stepOutgoingForTransition(EngineContext& ctx, float dt) {
    if (!outgoing_instance_ || !transition_.active() || !transition_.live()) return false;

    activateInstance(ctx, *outgoing_instance_, active_view_);
    auto* scene = dynamic_cast<Scene2DWallpaper*>(outgoing_instance_->wallpaper.get());
    Scene2DRuntime* runtime = scene ? scene->getRuntime() : nullptr;
    bool ok = false;
    if (runtime && outgoing_instance_->wallpaper) {
        outgoing_instance_->wallpaper->update(dt, ctx);
        outgoing_instance_->assets.updateVideoTextures(dt, ctx.scene.layers);
        parallax_update(ctx, dt, surface::width(), surface::height());
        runtime->setForceOffscreen(true);
        runtime->draw();
        transition_.updateSource(ctx, runtime->composedView(), runtime->composedImage(), surface::width(),
                                 surface::height());
        runtime->setForceOffscreen(false);
        ok = true;
    }
    activateInstance(ctx, *active_instance_, active_view_);
    return ok;
}

void WallpaperManager::tickOutgoingAudio(EngineContext& ctx, float dt) {
    if (!outgoing_instance_) return;
    activateInstance(ctx, *outgoing_instance_, active_view_);
    outgoing_instance_->assets.updateVideoTextures(dt, ctx.scene.layers);
    activateInstance(ctx, *active_instance_, active_view_);
}

void WallpaperManager::render(EngineContext& ctx) {
    if (active_instance_ && active_instance_->wallpaper) active_instance_->wallpaper->render(ctx);
}

void WallpaperManager::onResize(float width, float height) {
    if (active_instance_ && active_instance_->wallpaper) active_instance_->wallpaper->onResize(width, height);
}

void WallpaperManager::handleInput(const sapp_event* event, EngineContext& ctx) {
    if (active_instance_ && active_instance_->wallpaper) active_instance_->wallpaper->handleInput(event, ctx);
}

void WallpaperManager::pause() {
    if (active_instance_ && active_instance_->wallpaper) active_instance_->wallpaper->pause();
}

void WallpaperManager::resume() {
    // A user pause outlives window suspend and minimize.
    if (paused_) return;
    if (active_instance_ && active_instance_->wallpaper) active_instance_->wallpaper->resume();
}

void WallpaperManager::clear(EngineContext& ctx) {
    if (load_job_) {
        load_job_->cancelled = true;
        retired_jobs_.push_back(std::move(load_job_));
    }
    for (auto& job : retired_jobs_) {
        job->cancelled = true;
        job->drain();
        destroyInstance(ctx, job->instance);
    }
    retired_jobs_.clear();

    if (fading_group_ != AudioEngine::kDefaultGroup) AudioEngine::instance().setGroupVolume(fading_group_, 0.0f);
    fading_group_ = AudioEngine::kDefaultGroup;
    audio_crossfade_ = false;
    if (outgoing_instance_) destroyInstance(ctx, outgoing_instance_);
    if (active_instance_) {
        LOG_TAG_I("WALLPAPER_MGR", "Clearing active wallpaper instance...");
        destroyInstance(ctx, active_instance_);
        LOG_TAG_I("WALLPAPER_MGR", "Active wallpaper cleared.");
    }
}

void WallpaperManager::pollControl(EngineContext& ctx) {
    if (!control_) return;
    std::vector<SwitchRequest> requests;
    control_->poll(requests);
    if (paused_ && !requests.empty()) requestRedraw();
    for (SwitchRequest& request : requests) {
        if (request.has_paused) setPaused(request.paused);
        if (request.toggle_debug_ui) {
            ctx.debug.show_ui = !ctx.debug.show_ui;
            continue;
        }
        applyAudioRequest(ctx, request);
        applyLiveSettings(ctx, request);
        if (request.path.empty()) continue;
        if (active_instance_ && isSameWallpaper(*active_instance_, request) && !request.properties.empty()) {
            if (applyPropertiesInPlace(ctx, request.properties)) continue;
            // A bound key needs a rebuild: reload with every current value so earlier live changes survive it.
            UserProperties merged = ctx.user_properties;
            for (const auto& [key, value] : request.properties) merged.setFromString(key, value);
            request.properties = merged.toStrings();
        }
        // Keep only the newest request: an in-flight switch should not queue up.
        pending_switch_ = std::move(request);
    }
}

void WallpaperManager::applyAudioRequest([[maybe_unused]] EngineContext& ctx, const SwitchRequest& request) {
    AudioEngine& audio = AudioEngine::instance();
    if (request.has_volume || request.has_muted) {
        float volume = request.has_volume ? request.volume / 100.0f : audio.masterVolume();
        if (request.has_muted && request.muted) volume = 0.0f;
        audio.setMasterVolume(volume);
    }
    if (request.has_audio_processing) audio.setCaptureEnabled(request.audio_processing);

    if (request.audio_device.empty() || request.audio_device == audio.playbackDevice()) return;
    if (!audio.setPlaybackDevice(request.audio_device))
        LOG_TAG_W("WALLPAPER_MGR", "%s",
                  userMessage("could not open output '" + request.audio_device + "'; audio stays silent.",
                              "Pick a device with --audio-device, or list them with --list-audio-devices.", {}, "", {})
                      .c_str());
}

// Applies the options a running wallpaper takes without a reload. Scaling only goes to the same wallpaper or a
// request without a path; a switch to another wallpaper applies it when that wallpaper loads.
void WallpaperManager::applyLiveSettings(EngineContext& ctx, const SwitchRequest& request) {
    if (request.has_fps) ctx.fps_limit = request.fps;

    const bool same_wallpaper = active_instance_ && isSameWallpaper(*active_instance_, request);
    scaling_mode_t scaling = SCALING_FIT;
    if ((request.path.empty() || same_wallpaper) && scalingModeFromText(request.scaling, scaling))
        ctx.scene.scaling_mode = scaling;

    if (request.has_disable_mouse) {
        const bool turns_on = request.disable_mouse && !ctx.disable_mouse;
        ctx.disable_mouse = request.disable_mouse;
        if (turns_on) {
            ctx.input.mouse_position_valid = false;
            ctx.input.buttons = 0;
        }
    }

    if (request.has_disable_parallax && request.disable_parallax != ctx.disable_parallax) {
        ctx.disable_parallax = request.disable_parallax;
        if (dynamic_cast<Scene2DWallpaper*>(getActiveWallpaper())) applyParallaxScene(ctx, ctx.scene.general);
    }
}

void WallpaperManager::setPaused(bool paused) {
    if (paused == paused_) return;
    paused_ = paused;
    // Audio stops at once, also while a new wallpaper is still loading.
    AudioEngine::instance().setPaused(paused);
    redraw_due_ = true;
    if (paused) return;
    resume_frame_ = true;
    frozen_applied_ = false;
    resume();
}

void WallpaperManager::freezeIfSettled() {
    if (!paused_) return;
    // Work in progress keeps the new wallpaper running; it is paused once, when the work settles.
    if (hasPendingWork()) {
        frozen_applied_ = false;
        return;
    }
    if (frozen_applied_) return;
    frozen_applied_ = true;
    pause();
}

bool WallpaperManager::hasPendingWork() const {
    if (hasPendingSwitch() || load_job_ || outgoing_instance_ || !retired_jobs_.empty() || isTransitioning())
        return true;
    const auto* web = dynamic_cast<const WebWallpaper*>(getActiveWallpaper());
    return web && !web->firstFrameSeen();
}

// Returns the flag and clears it, so each frame consumes it once.
static bool takeFlag(bool& flag) {
    const bool value = flag;
    flag = false;
    return value;
}

bool WallpaperManager::takeRedraw() {
    return takeFlag(redraw_due_);
}

bool WallpaperManager::takeResumeFrame() {
    return takeFlag(resume_frame_);
}

bool WallpaperManager::takePendingSwitch(SwitchRequest& out) {
    if (!pending_switch_) return false;
    out = std::move(*pending_switch_);
    pending_switch_.reset();
    return true;
}

bool WallpaperManager::beginPendingSwitch(EngineContext& ctx) {
    SwitchRequest request;
    const bool requested = takePendingSwitch(request);
    if (requested) {
        if (load_job_) {
            if (load_job_->held_snapshot) transition_.cancel();
            load_job_->cancel();
            retired_jobs_.push_back(std::move(load_job_));
        }
        if (outgoing_instance_) {
            if (fading_group_ != AudioEngine::kDefaultGroup)
                AudioEngine::instance().setGroupVolume(fading_group_, 0.0f);
            fading_group_ = AudioEngine::kDefaultGroup;
            audio_crossfade_ = false;
            if (active_instance_) AudioEngine::instance().setGroupVolume(active_instance_->audio_group, 1.0f);
            auto retired = std::make_shared<LoadJob>();
            retired->cancel();
            retired->instance = std::move(outgoing_instance_);
            retired_jobs_.push_back(std::move(retired));
        }
        transition_.cancel();
        auto job = std::make_shared<LoadJob>();
        job->request = request;
        job->config = transition_config_;
        job->config.selection = request.transition;
        job->config.duration_ms = request.transition_time_ms > 0 ? request.transition_time_ms : 1000;
        job->config.continue_previous = request.continue_previous;
        if (job->config.selection == lwe::transition::kSelectionRandom) {
            random_seed_ = random_seed_ * 1664525u + 1013904223u;
            job->config.selection = lwe::transition::pickRandomEffect(random_seed_);
        }
        job->instance = std::make_unique<WallpaperInstance>();
        auto& instance = *job->instance;
        instance.pass_action = ctx.pass_action;
        instance.state.scene.scaling_mode = ctx.scene.scaling_mode;
        scaling_mode_t requested_scaling = SCALING_FIT;
        if (scalingModeFromText(request.scaling, requested_scaling))
            instance.state.scene.scaling_mode = requested_scaling;
        instance.state.is_pkg = request.is_pkg;
        instance.state.wallpaper_path = request.path;
        instance.state.source_path = request.path;
        if (shared_assets_) instance.assets.attachShared(shared_assets_);
        job->preparation = preparationPool().enqueue([job] {
            try {
                if (job->cancelled) return false;
                vfs::ScopedBinding binding({});
                const auto& request = job->request;
                const std::string root = prepareReplacementRoot(request);
                if (root.empty() || job->cancelled) return false;
                job->instance->package = vfs::currentPackage();
                job->info = ProjectInfo::detect(root);
                attachPreset(job->info, request.path);
                if (!WallpaperLoader::canLoad(job->info)) return false;
                job->instance->state.asset_root = root;
                job->instance->state.user_properties =
                    WallpaperLoader::prepareProperties(job->info, request.properties);
                if (job->info.type == ProjectType::Scene &&
                    !wallpaper_engine::parseSceneFile(job->info.entry.c_str(), job->document,
                                                      &job->instance->state.user_properties))
                    return false;
                job->instance->assets.prepareWallpaper(root.c_str());
                if (job->info.type == ProjectType::Scene && !job->instance->assets.prepareSceneAssets(job->document))
                    return false;
                if (job->info.type == ProjectType::Video)
                    if (!job->instance->assets.prepareVideo(job->info.entry.c_str())) return false;
                return !job->cancelled;
            } catch (const std::exception& error) {
                job->error = error.what();
                return false;
            }
        });
        if (!request.continue_previous && job->config.selection != lwe::transition::kSelectionNone) {
            if (auto* scene = dynamic_cast<Scene2DWallpaper*>(getActiveWallpaper())) {
                if (auto* runtime = scene->getRuntime()) {
                    runtime->setForceOffscreen(true);
                    runtime->draw();
                    job->held_snapshot = transition_.begin(ctx, runtime->composedView(), runtime->composedImage(),
                                                           surface::width(), surface::height(), job->config);
                    runtime->setForceOffscreen(false);
                    if (job->held_snapshot) {
                        transition_.setLive(false);
                        transition_.hold();
                    }
                }
            }
        }
        load_job_ = std::move(job);
        if (request.has_fps) ctx.fps_limit = request.fps;
    }
    pollLoad(ctx);
    return requested;
}

void WallpaperManager::pollLoad(EngineContext& ctx) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
    for (auto it = retired_jobs_.begin(); it != retired_jobs_.end();) {
        auto& job = *it;
        if (job->preparation.valid() &&
            job->preparation.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        if (job->preparation.valid()) job->preparation.get();
        if (job->instance->audio_group != AudioEngine::kDefaultGroup)
            AudioEngine::instance().setGroupVolume(job->instance->audio_group, 0.0f);
        if (job->instance->wallpaper) {
            activateInstance(ctx, *job->instance, active_view_);
            auto* scene = dynamic_cast<Scene2DWallpaper*>(job->instance->wallpaper.get());
            const bool cleaned = !scene || scene->stepCleanup(std::chrono::milliseconds(2));
            if (active_instance_) activateInstance(ctx, *active_instance_, active_view_);
            if (!cleaned) {
                ++it;
                break;
            }
        }
        destroyInstance(ctx, job->instance);
        it = retired_jobs_.erase(it);
        break;
    }
    if (active_instance_) {
        ScriptEngine::instance().setActiveScope(ctx.scene.scripts);
        ScriptEngine::instance().setCreationScope(ctx.scene.scripts);
    }
    if (!load_job_ || std::chrono::steady_clock::now() >= deadline) return;
    auto& job = *load_job_;
    ++job.preparation_frames;
    const auto frame_time = std::chrono::steady_clock::now();
    job.max_frame_ms =
        std::max(job.max_frame_ms, std::chrono::duration<double, std::milli>(frame_time - job.last_frame).count());
    job.last_frame = frame_time;
    if (job.state == LoadJob::State::Preparing) {
        if (job.preparation.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        if (!job.pollPreparation()) {
            LOG_TAG_E("WALLPAPER_MGR", "Preparation failed for %s: %s", job.request.path.c_str(), job.error.c_str());
            if (job.held_snapshot) transition_.cancel();
            job.state = LoadJob::State::Failed;
            retired_jobs_.push_back(std::move(load_job_));
            return;
        }
        LOG_TAG_I("WALLPAPER_MGR", "CPU preparation ready for %s after %.2fms", job.request.path.c_str(),
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - job.started).count());
        job.instance->audio_group = AudioEngine::instance().createGroup();
        AudioEngine::instance().setGroupVolume(job.instance->audio_group, 0.0f);
        activateInstance(ctx, *job.instance, active_view_);
        ScriptEngine::instance().setAssetsDir(std::string(ctx.engine_path) + "/assets");
        ScriptEngine::instance().setWallpaperId(std::filesystem::path(job.request.path).filename().string());
        applyTextureBounds(ctx);
        configureAssets(job.instance->assets);
        if (job.info.type == ProjectType::Scene) {
            auto scene = std::make_unique<Scene2DWallpaper>(ctx);
            scene->beginLoadDocument(std::move(job.document), ctx);
            job.instance->wallpaper = std::move(scene);
        } else {
            if (job.info.type == ProjectType::Video) {
                job.instance->assets.setVideoPlayback(job.info.video.rate, job.info.video.volume);
                if (job.info.video.fit == VideoFit::Fill && ctx.scene.scaling_mode == SCALING_FIT)
                    ctx.scene.scaling_mode = SCALING_COVER;
                auto video = std::make_unique<VideoWallpaper>(ctx);
                if (video->load(job.info.entry, ctx)) {
                    video->beginPrewarmLoaded(ctx);
                    job.instance->wallpaper = std::move(video);
                }
            } else {
                const auto overrides = ctx.cli_properties;
                ctx.cli_properties = job.request.properties;
                job.instance->wallpaper = WallpaperLoader::load(job.info, ctx);
                ctx.cli_properties = overrides;
            }
        }
        job.state = LoadJob::State::Graphics;
        if (active_instance_) activateInstance(ctx, *active_instance_, active_view_);
    }
    if (job.state == LoadJob::State::Graphics && std::chrono::steady_clock::now() < deadline) {
        activateInstance(ctx, *job.instance, active_view_);
        auto* scene = dynamic_cast<Scene2DWallpaper*>(job.instance->wallpaper.get());
        // Only scene wallpapers build their layers step by step; video and web are ready once created.
        const bool done = job.info.type != ProjectType::Scene || !scene || scene->stepLoad(std::max(std::chrono::milliseconds(1),
                                                             std::chrono::duration_cast<std::chrono::milliseconds>(
                                                                 deadline - std::chrono::steady_clock::now())),
                                                    ctx);
        const bool failed = !job.instance->wallpaper || (scene && scene->loadingFailed());
        if (active_instance_) activateInstance(ctx, *active_instance_, active_view_);
        if (active_instance_) {
            ScriptEngine::instance().setActiveScope(ctx.scene.scripts);
            ScriptEngine::instance().setCreationScope(ctx.scene.scripts);
        }
        if (failed) {
            LOG_TAG_E("WALLPAPER_MGR", "Graphics setup failed for %s", job.request.path.c_str());
            if (job.held_snapshot) transition_.cancel();
            job.state = LoadJob::State::Failed;
            retired_jobs_.push_back(std::move(load_job_));
        } else if (done) {
            job.instance->assets.releaseDecodedTextures();
            job.markReady();
            if (job.canCommit()) commitLoad(ctx);
        }
    }
}

void WallpaperManager::commitLoad(EngineContext& ctx) {
    const auto request = load_job_->request;
    const auto config = load_job_->config;
    AudioEngine& audio = AudioEngine::instance();
    // A new switch supersedes an in-flight fade: drop its outgoing instance/group.
    if (outgoing_instance_) {
        destroyInstance(ctx, outgoing_instance_);
        audio.setGroupVolume(fading_group_, 0.0f);
        fading_group_ = AudioEngine::kDefaultGroup;
        audio_crossfade_ = false;
    }

    const bool has_old = active_instance_ && ctx.audio_group != AudioEngine::kDefaultGroup;
    const AudioEngine::GroupId old_group = ctx.audio_group;
    const lwe::transition::AudioSwitchPlan plan =
        lwe::transition::planAudioSwitch(active_instance_ != nullptr, has_old, config.selection);

    bool captured = load_job_->held_snapshot;
    if (captured) transition_.startHeld(config);
    if (!captured && config.selection != lwe::transition::kSelectionNone) {
        if (auto* scene = dynamic_cast<Scene2DWallpaper*>(getActiveWallpaper())) {
            if (Scene2DRuntime* runtime = scene->getRuntime()) {
                runtime->setForceOffscreen(true);
                runtime->draw();
                captured = transition_.begin(ctx, runtime->composedView(), runtime->composedImage(), surface::width(),
                                             surface::height(), config);
                if (captured) transition_.setLive(config.continue_previous);
                runtime->setForceOffscreen(false);
            }
        }
    }
    // Without a transition, drop any in-flight or held snapshot so it can't stick.
    if (!captured) transition_.cancel();

    outgoing_instance_ = std::move(active_instance_);
    active_instance_ = std::move(load_job_->instance);
    activateInstance(ctx, *active_instance_, active_view_);
    if (!captured) audio.setGroupVolume(active_instance_->audio_group, 1.0f);

    // Commit at the frame boundary, after the incoming graphics are ready.
    const AudioEngine::GroupId new_group = ctx.audio_group;
    LOG_TAG_I("WALLPAPER_MGR", "audio switch: old_group=%u new_group=%u fade=%d cut=%d", (unsigned)old_group,
              (unsigned)new_group, plan.fade_old ? 1 : 0, plan.destroy_old_now ? 1 : 0);
    if (plan.destroy_old_now) {
        audio.setGroupVolume(old_group, 0.0f);
        if (outgoing_instance_) {
            auto retired = std::make_shared<LoadJob>();
            retired->cancel();
            retired->instance = std::move(outgoing_instance_);
            retired_jobs_.push_back(std::move(retired));
        }
    } else if (plan.fade_old) {
        fading_group_ = old_group;
        active_group_ = new_group;
        audio_crossfade_ = true;
    } else {
        fading_group_ = AudioEngine::kDefaultGroup;
        active_group_ = new_group;
        audio_crossfade_ = false;
    }
    LOG_TAG_I("WALLPAPER_MGR", "Switched to %s after %.2fms preparation; fade=%dms", request.path.c_str(),
              std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - load_job_->started).count(),
              config.duration_ms);
    LOG_TAG_I("WALLPAPER_MGR", "Preparation playback: %u frames, max presented interval %.2fms",
              load_job_->preparation_frames, load_job_->max_frame_ms);
    // Re-apply the layout so a changed scaling takes effect without a restart.
    onResize((float)surface::width(), (float)surface::height());
    load_job_.reset();
}

void WallpaperManager::updateTransition(float dt) {
    const bool was_active = transition_.active();
    transition_.update(dt);
    if (was_active && !transition_.active()) LOG_TAG_I("WALLPAPER_MGR", "Visual transition completed");

    if (!audio_crossfade_) return;
    AudioEngine& audio = AudioEngine::instance();
    if (transition_.active()) {
        const float progress = transition_.progress();
        audio.setGroupVolume(fading_group_, 1.0f - progress);
        audio.setGroupVolume(active_group_, progress);
        return;
    }
    // Fade finished: the outgoing instance is torn down in update(ctx).
    audio.setGroupVolume(active_group_, 1.0f);
    audio_crossfade_ = false;
}
