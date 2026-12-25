#ifndef IMAGE_LAYER_H
#define IMAGE_LAYER_H

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "shared/assets/content_bounds.h"
#include "shared/assets/tex_decoder.h"
#include "shared/graphics/gfx_resource.h"
#include "shared/graphics/pass_util.h"
#include "shared/graphics/texture_size.h"
#include "wallpaper/2d/layers/image/puppet_margins.h"
#include "wallpaper/2d/layers/layer.h"
#include "wallpaper/2d/parser/scene_document.h"
#include "wallpaper/2d/puppet/mdl_parser.h"
#include "wallpaper/2d/puppet/puppet_pose.h"
#include "wallpaper/2d/script/scene_script.h"

struct EngineContext;
class Effect;
class IRenderObserver;
class ShaderPass;

class ImageLayer : public Layer {
   public:
    GfxImage img;
    GfxView cached_view;
    bool solid_layer = false;
    bool is_fullscreen = false;
    bool is_compose_region = false;
    bool copy_background = false;
    // Scene object alignment: which corner or edge sits on the object's origin.
    std::string alignment = "center";
    // Follows the scene clock until a script takes control; join() hands it back.
    struct SpriteClock {
        bool joined = true;
        double time = 0.0;
        double rate = 1.0;
        bool playing = true;
    };
    SpriteClock sprite_clock;
    bool hasSpriteAnimation() const {
        return !texture_metadata.animation_frames.empty();
    }
    bool spriteGet(const std::string& field, double now, double& out) const;
    bool spriteSet(const std::string& field, double value, double now);
    bool spriteCommand(const std::string& command, double now);

    int puppetLayerIndex(const std::string& name) const;
    bool puppetLayerGet(size_t index, const std::string& field, double& out) const;
    bool puppetLayerGetString(size_t index, const std::string& field, std::string& out) const;
    bool puppetLayerSet(size_t index, const std::string& field, double value);
    bool puppetLayerCommand(size_t index, const std::string& command);
    size_t puppetLayerCount() const {
        return puppet_layers.size();
    }
    int puppetLayerCreate(const std::string& animation, double rate, double blend, bool additive, bool once,
                          bool remove_when_done, const std::string& name);
    bool puppetLayerDestroy(size_t index);
    void setRootMotion(bool enabled) {
        puppet_pose.root_motion = enabled;
    }
    bool rootMotion() const {
        return puppet_pose.root_motion;
    }
    void clearEffectTargets(const std::vector<std::string>& names);
    const wallpaper_engine::MdlModel& puppetModel() const {
        return puppet;
    }
    bool perspective = false;  // IModelLayer.perspective: kept for scripts, the 2D renderer does not use it

    // Bone angles are in degrees; the matrix field is read only.
    size_t boneCount() const {
        return puppet.bones.size();
    }
    int boneIndex(const std::string& name) const;
    std::string boneName(size_t bone) const;
    int boneParent(size_t bone) const;
    bool boneGet(size_t bone, const std::string& field, std::vector<double>& out) const;
    bool boneSet(size_t bone, const std::string& field, const std::vector<double>& value);
    void boneReset(size_t bone);
    bool puppetLayerTakeEnded(size_t index);

    void setAlpha(float alpha) {
        tint[3] = alpha;
        alpha_script_value = alpha;
        alpha_from_script = true;
    }
    // Changes the scene's base alpha; update() copies it into tint each frame unless a timeline or script drives alpha.
    void setBaseAlpha(float alpha) {
        alpha_document.alpha = alpha;
        tint[3] = alpha;
        alpha_script_value = alpha;
        alpha_from_script = false;
    }
    bool alpha_from_timeline = false;  // SceneAnimations writes tint[3]; the per-layer alpha curve is not evaluated
    bool cursor_solid = false;         // scene `solid`: receives cursor events (not the plain-colour solid layer)
    int color_blend_mode = 0;

    ImageLayer(const char* name, GfxImage img);
    virtual ~ImageLayer();

    static ImageLayer* createFromDocument(const wallpaper_engine::SceneObjectDocument& doc, EngineContext& ctx);
    static ImageLayer* createBaseFromDocument(const wallpaper_engine::SceneObjectDocument& doc, EngineContext& ctx);
    void addEffectFromDocument(const wallpaper_engine::EffectInstanceDocument& doc, EngineContext& ctx);
    void addEffect(Effect* effect) {
        if (effect) effects.push_back(effect);
    }

    void update(float dt, EngineContext& ctx) override;
    void draw(EngineContext& ctx) override;
    void drawDebug(EngineContext& ctx) override;
    std::array<float, 8> screenCorners(EngineContext& ctx) const;
    bool requiresSceneColor() const;
    bool prewarmEffectTargetsStep(EngineContext& ctx, size_t& cursor, sg_image source_image = {SG_INVALID_ID});
    void drawComposite(EngineContext& ctx, sg_view scene_view);
    void renderRegionEffectChain(EngineContext& ctx, sg_image scene_image, sg_view scene_view);

    void start() override;
    void stop() override;
    void pause() override;
    void resume() override;

    bool usesTexture(sg_image i) const override {
        return img.id == i.id;
    }
    bool usesTexturePath(const std::string& p) const override {
        return !path.empty() && (path == p || path.find(p) != std::string::npos);
    }

    wallpaper_engine::VideoTexture* bound_video_decoder = nullptr;

   private:
    struct EffectTarget {
        GfxView attachment_view;
        GfxView texture_view;
        GfxImage image;
        int width = 0;
        int height = 0;

        void reset() {
            attachment_view = {};
            texture_view = {};
            image = {};
            width = 0;
            height = 0;
        }

        bool create(int w, int h) {
            reset();
            sg_image_desc image_desc = {};
            image_desc.usage.color_attachment = true;
            image_desc.width = w;
            image_desc.height = h;
            image_desc.pixel_format = SG_PIXELFORMAT_RGBA8;
            image_desc.sample_count = 1;
            image = makeTargetImage(image_desc);
            if (image.id == SG_INVALID_ID) return false;

            sg_view_desc texture_desc = {};
            texture_desc.texture.image = image;
            texture_view = sg_make_view(&texture_desc);

            sg_view_desc attachment_desc = {};
            attachment_desc.color_attachment.image = image;
            attachment_view = sg_make_view(&attachment_desc);

            if (texture_view.id == SG_INVALID_ID || attachment_view.id == SG_INVALID_ID) {
                reset();
                return false;
            }

            width = w;
            height = h;
            return true;
        }
    };

    struct NamedRenderTarget {
        EffectTarget buffers[2];
        int write_index = 0;
        int target_width = 0;
        int target_height = 0;
        bool has_rendered = false;
        std::string name;

        bool ensureSize(int w, int h, const std::string& target_name) {
            name = target_name;
            if (target_width == w && target_height == h && buffers[0].image.id != SG_INVALID_ID &&
                buffers[1].image.id != SG_INVALID_ID) {
                return true;
            }
            reset();
            if (!buffers[0].create(w, h) || !buffers[1].create(w, h)) {
                reset();
                return false;
            }
            target_width = w;
            target_height = h;
            write_index = 0;
            has_rendered = false;
            return true;
        }

        EffectTarget& currentWrite() {
            return buffers[write_index];
        }
        const EffectTarget& currentRead() const {
            return has_rendered ? buffers[1 - write_index] : buffers[write_index];
        }
        void swap() {
            write_index = 1 - write_index;
            has_rendered = true;
        }
        void reset() {
            buffers[0].reset();
            buffers[1].reset();
            write_index = 0;
            target_width = 0;
            target_height = 0;
            has_rendered = false;
        }
    };
    void loadMaterial(const char* mat_rel_path, EngineContext& ctx);
    void loadModel(const char* mdl_rel_path, EngineContext& ctx);
    void dropFinishedPuppetLayers();
    void loadPuppet(const char* mdl_rel_path, EngineContext& ctx);
    void setPuppetLayers();
    bool ensurePuppetTarget(int width, int height);
    bool renderPuppet(EngineContext& ctx);
    void updatePuppetPositions(int width, int height);
    void updateCachedView();
    void updateAnimatedFrame(EngineContext& ctx);
    bool ensureEffectTargets(EngineContext& ctx, sg_image source_image = {SG_INVALID_ID});
    // Target size for a layer whose authored size is width x height, under the --resolution setting.
    std::pair<int, int> layerTargetSize(EngineContext& ctx, int width, int height) const;
    // Pixel-art layers grow their effect targets to the displayed size; others use layerTargetSize.
    std::pair<int, int> effectTargetSize(EngineContext& ctx, int width, int height) const;
    // On-screen size in physical pixels, with the reference-size scale applied.
    std::pair<double, double> displayedPixelSize(EngineContext& ctx) const;

   public:
    void renderEffectChain(EngineContext& ctx, sg_image src_img = {SG_INVALID_ID}, sg_view src_view = {SG_INVALID_ID});
    // The image the effect chain read this frame (the scene for a post-process layer); shown in the inspector.
    sg_image effect_source_image = {SG_INVALID_ID};
    sg_view effect_source_view = {SG_INVALID_ID};
    // Authored size and the offscreen target this layer is drawn through; shown in the inspector.
    struct RenderSizeInfo {
        const char* target = "none";  // "puppet", "effects" or "none"
        int authored_width = 0;
        int authored_height = 0;
        int target_width = 0;
        int target_height = 0;
    };
    RenderSizeInfo renderSizeInfo() const;

   private:
    struct ChainState {
        sg_image layer_source_image = {SG_INVALID_ID};
        sg_view layer_source_view = {SG_INVALID_ID};
        sg_image input_image = {SG_INVALID_ID};
        sg_view input_view = {SG_INVALID_ID};
        sg_image chain_image = {SG_INVALID_ID};
        sg_view chain_view = {SG_INVALID_ID};
        int write_index = 0;
        bool rendered_any = false;
        int draw_order = 0;
    };

    struct PassInputs {
        sg_image image = {SG_INVALID_ID};
        sg_view view = {SG_INVALID_ID};
        std::array<sg_image, 11> override_images;
        std::array<sg_view, 11> override_views;
        bool has_overrides = false;
    };

    PassInputs resolvePassInputs(const ShaderPass& pass, const ChainState& state);
    void advanceChain(ChainState& state, NamedRenderTarget* named_target);
    void tracePass(IRenderObserver& diag, EngineContext& ctx, const Effect& effect, const ShaderPass& pass,
                   int effect_index, int pass_index, const PassInputs& inputs, ChainState& state,
                   NamedRenderTarget* named_target, sg_image output_image, int target_width, int target_height);

    EffectTarget effect_targets[2];
    EffectTarget region_source;
    EffectTarget animated_frame;
    wallpaper_engine::TextureMetadata texture_metadata;
    GfxImage animation_page;
    GfxView animation_page_view;
    uint32_t animation_page_index = 0;
    const wallpaper_engine::TextureAnimationFrame* current_texture_frame = nullptr;
    int effect_target_width = 0;
    int effect_target_height = 0;
    // A base-material effect renders at the authored quad size, not textures[0]'s size (often a mask).
    bool base_effect_uses_authored_size = false;
    sg_image effect_output_image = {SG_INVALID_ID};
    sg_view effect_output_view = {SG_INVALID_ID};
    std::map<std::string, NamedRenderTarget> named_effect_targets;
    float effect_logical_scale = 1.0f;
    uint64_t effect_chain_signature = 0;

    bool effectSourceIsDynamic() const {
        return has_puppet_mesh || bound_video_decoder || current_texture_frame ||
               animated_frame.image.id != SG_INVALID_ID;
    }
    // Lets effect passes that only resample the texture skip the empty remainder.
    content_bounds::Rect source_content;
    bool source_opaque = false;
    std::map<const ShaderPass*, content_bounds::Rect> pass_active_regions;
    const content_bounds::Rect& passActiveRegion(EngineContext& ctx, const ShaderPass& pass);
    content_bounds::Rect output_region;
    GfxBuffer output_quad;

   protected:
    sg_buffer source_quad = {SG_INVALID_ID};

   private:
    content_bounds::Rect output_quad_region;
    // A buffer takes one update per frame.
    uint64_t output_quad_frame = UINT64_MAX;
    void updateOutputQuad(EngineContext& ctx);
    bool effectChainCanCrop() const;
    uint64_t effectChainSignature(EngineContext& ctx, sg_image base_image, sg_view base_view);

   protected:
    struct ScreenRect {
        float x = 0.0f;
        float y = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
        float rotation = 0.0f;
    };
    // Text layers override this to anchor the sprite to the alignment corner.
    virtual ScreenRect screenRect(EngineContext& ctx) const;

    // Call after ImageLayer::update, which resets the picture each frame.
    bool renderGeometry(EngineContext& ctx, int width, int height, const std::function<void()>& draw,
                        const puppet_margins::Margins& margins = {});

    wallpaper_engine::ImageObjectDocument alpha_document;
    std::unique_ptr<SceneScript> alpha_script;
    double alpha_script_value = 1.0;
    bool alpha_script_started = false;  // init() runs on the first update, once the whole scene exists
    bool alpha_from_script = false;     // Direct thisLayer.alpha writes persist across image updates.
    void updateAlpha(EngineContext& ctx);
    virtual float baseAlphaScale() const {
        return 1.0f;
    }

   private:
    // screenRect, grown by the puppet's margins when a puppet is drawn.
    ScreenRect drawRect(EngineContext& ctx) const;
    wallpaper_engine::MdlModel puppet;
    bool has_puppet_mesh = false;
    bool puppet_resolved = false;
    GfxBuffer puppet_position_buffer;
    GfxBuffer puppet_uv_buffer;
    GfxBuffer puppet_index_buffer;
    int puppet_index_count = 0;
    std::vector<float> puppet_skinned;
    std::vector<float> puppet_positions;
    EffectTarget puppet_target;
    EffectTarget puppet_straight;
    wallpaper_engine::PuppetPose puppet_pose;
    std::vector<wallpaper_engine::PuppetAnimationLayer> puppet_layers;
    puppet_margins::Margins puppet_margin;
    int puppet_layer_width = 1;
    int puppet_layer_height = 1;
};

#endif  // IMAGE_LAYER_H
