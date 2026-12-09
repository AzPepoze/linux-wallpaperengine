#include "effect_resolution.h"
#include "image_layer.h"
#include "shared/core/engine_context.h"
#include "shared/core/logger.h"
#include "shared/core/resolution.h"
#include "wallpaper/2d/effects/effect.h"

std::pair<int, int> ImageLayer::layerTargetSize(EngineContext& ctx, int width, int height) const {
    if (ctx.resolution.mode == resolution::Setting::Mode::Native) return {width, height};
    const auto [displayed_width, displayed_height] = displayedPixelSize(ctx);
    return resolution::targetSize(width, height, displayed_width, displayed_height);
}

std::pair<int, int> ImageLayer::effectTargetSize(EngineContext& ctx, int width, int height) const {
    const bool nearest = (texture_metadata.flags & wallpaper_engine::kTextureFlagNoInterpolation) != 0;
    if (!nearest || ctx.resolution.mode == resolution::Setting::Mode::Native) return layerTargetSize(ctx, width, height);
    const auto [displayed_width, displayed_height] = displayedPixelSize(ctx);
    return resolution::upscaledTargetSize(width, height, displayed_width, displayed_height);
}

std::pair<double, double> ImageLayer::displayedPixelSize(EngineContext& ctx) const {
    const ScreenRect rect = screenRect(ctx);
    const double sx = ctx.renderer.view_width > 0 && ctx.scene.physical_view_width > 0
                          ? ctx.scene.physical_view_width / ctx.renderer.view_width
                          : 1.0;
    const double sy = ctx.renderer.view_height > 0 && ctx.scene.physical_view_height > 0
                          ? ctx.scene.physical_view_height / ctx.renderer.view_height
                          : 1.0;
    const double angle = rect.rotation * 3.141592653589793 / 180.0;
    const double c = std::cos(angle), s = std::sin(angle);
    const double ratio =
        resolution::referenceRatio(ctx.resolution, ctx.scene.physical_view_width, ctx.scene.physical_view_height);
    return {rect.width * std::hypot(c * sx, s * sy) * ratio, rect.height * std::hypot(s * sx, c * sy) * ratio};
}

ImageLayer::RenderSizeInfo ImageLayer::renderSizeInfo() const {
    RenderSizeInfo info;
    if (img.id != SG_INVALID_ID) {
        const texture_size::Size authored = texture_size::of(img);
        info.authored_width = authored.width;
        info.authored_height = authored.height;
    }
    if (puppet_resolved && puppet_target.image.id != SG_INVALID_ID) {
        info.target = "puppet";
        info.target_width = puppet_target.width;
        info.target_height = puppet_target.height;
    } else if (effect_target_width > 0 && effect_targets[0].image.id != SG_INVALID_ID) {
        info.target = "effects";
        info.target_width = effect_target_width;
        info.target_height = effect_target_height;
    }
    return info;
}

bool ImageLayer::ensureEffectTargets(EngineContext& ctx, sg_image source_image) {
    sg_image target_source = source_image.id != SG_INVALID_ID ? source_image : (sg_image)img;
    if (target_source.id == SG_INVALID_ID) return false;
    const texture_size::Size source_size = texture_size::of(target_source);
    if (source_size.width <= 0 || source_size.height <= 0) return false;
    int width = source_size.width;
    int height = source_size.height;
    if (base_effect_uses_authored_size && size[0] > 0.0f && size[1] > 0.0f) {
        width = std::max(1, (int)std::lround(size[0]));
        height = std::max(1, (int)std::lround(size[1]));
    }
    // Layers larger than the screen run effects at on-screen size; resolution uniforms keep the authored size.
    bool eligible = !is_fullscreen && !copy_background && !is_compose_region && !effects.empty();
    for (const Effect* effect : effects) {
        if (!effect || effect->passes.empty()) {
            eligible = false;
            break;
        }
        for (const ShaderPass* pass : effect->passes) {
            bool composite_binding = false;
            if (pass) {
                for (const auto& [slot, binding] : pass->render_texture_bindings)
                    composite_binding = composite_binding || effect_resolution::isCompositeBinding(binding);
            }
            if (!pass || pass->pixel_exact || composite_binding || pass->pass_textures.texture0.id != SG_INVALID_ID) {
                eligible = false;
                break;
            }
        }
        if (!eligible) break;
    }
    if (eligible) {
        const auto dimensions = effectTargetSize(ctx, width, height);
        width = dimensions.first;
        height = dimensions.second;
    }
    effect_logical_scale = std::max(1.0f, (float)source_size.width / (float)std::max(1, width));
    if (effect_target_width == width && effect_target_height == height && effect_targets[0].image.id != SG_INVALID_ID &&
        effect_targets[1].image.id != SG_INVALID_ID && effect_targets[0].texture_view.id != SG_INVALID_ID &&
        effect_targets[1].texture_view.id != SG_INVALID_ID && effect_targets[0].attachment_view.id != SG_INVALID_ID &&
        effect_targets[1].attachment_view.id != SG_INVALID_ID) {
        return true;
    }
    for (int index = 0; index < 2; ++index) {
        effect_targets[index].reset();
    }
    effect_target_width = width;
    effect_target_height = height;
    effect_output_image = {SG_INVALID_ID};
    effect_output_view = {SG_INVALID_ID};
    for (int index = 0; index < 2; ++index) {
        if (!effect_targets[index].create(effect_target_width, effect_target_height)) {
            effect_log.error("Failed to create effect ping-pong target for layer %s", name.c_str());
            return false;
        }
    }
    return true;
}

bool ImageLayer::prewarmEffectTargetsStep(EngineContext& ctx, size_t& cursor, sg_image source_image) {
    const sg_image target_source = source_image.id != SG_INVALID_ID ? source_image : (sg_image)img;
    if (effects.empty() || target_source.id == SG_INVALID_ID) return true;
    if (cursor == 0) {
        ensureEffectTargets(ctx, target_source);
        cursor = 1;
        return false;
    }

    size_t pass_cursor = 1;
    for (const Effect* effect : effects) {
        if (!effect) continue;
        for (const ShaderPass* pass : effect->passes) {
            if (pass_cursor++ != cursor) continue;
            if (!pass->render_target.empty() && effect_target_width > 0 && effect_target_height > 0) {
                const float scale = pass->render_scale > 0.0f ? pass->render_scale : 1.0f;
                const int width = std::max(1, (int)std::lround(effect_target_width / scale));
                const int height = std::max(1, (int)std::lround(effect_target_height / scale));
                auto& target = named_effect_targets[pass->render_target];
                target.ensureSize(width, height, pass->render_target);
            }
            ++cursor;
            return false;
        }
    }
    return true;
}
