#include "image_layer.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "image_parser.h"
#include "shared/core/engine_context.h"
#include "shared/core/logger.h"
#include "shared/core/utils.h"
#include "shared/graphics/backend/gpu_debug_labels.h"
#include "shared/graphics/backend/gpu_timing.h"
#include "shared/graphics/diagnostics/render_observer.h"
#include "shared/graphics/render.h"
#include "wallpaper/2d/alpha_curve.h"
#include "wallpaper/2d/tree/scene_tree.h"

ImageLayer::ImageLayer(const char* name, GfxImage img) : Layer(name), img(std::move(img)) {}

ImageLayer::~ImageLayer() {
    animated_frame.reset();
    animation_page_view = {};
    animation_page = {};
    for (auto& target : effect_targets) {
        target.reset();
    }
    for (auto& [name, rt] : named_effect_targets) {
        rt.reset();
    }
    cached_view = {};
    img = {};
}

void ImageLayer::updateCachedView() {
    if (img.id != SG_INVALID_ID) {
        sg_view_desc v_desc = {};
        v_desc.texture.image = img;
        cached_view = sg_make_view(&v_desc);
    }
}

void ImageLayer::updateAlpha(EngineContext& ctx) {
    if (alpha_script) {
        if (!alpha_script_started) {
            alpha_script_started = true;
            ScriptValue start = ScriptValue::makeNumber(alpha_script_value);
            if (alpha_script->initValue(start)) alpha_script_value = start.number;
        }
        double input = alpha_script_value;
        if (alpha_from_timeline)
            input = tint[3];
        else if (!alpha_document.alpha_keys.empty())
            input = evaluateImageAlpha(alpha_document, ctx.time);
        ScriptValue alpha = ScriptValue::makeNumber(input);
        if (alpha_script->updateValue(alpha)) alpha_script_value = alpha.number;
        tint[3] = std::clamp((float)alpha_script_value, 0.0f, 1.0f);
    } else if (!alpha_from_timeline && !alpha_from_script) {
        tint[3] = std::clamp(baseAlphaScale(), 0.0f, 1.0f) * evaluateImageAlpha(alpha_document, ctx.time);
    }
}

void ImageLayer::update(float dt, EngineContext& ctx) {
    updateAlpha(ctx);
    if (is_fullscreen || is_compose_region) return;
    if (has_puppet_mesh) {
        puppet_pose.advance(puppet, puppet_layers, dt);
        dropFinishedPuppetLayers();
    }
    if (!sprite_clock.joined && sprite_clock.playing) sprite_clock.time += (double)dt * sprite_clock.rate;
    updateAnimatedFrame(ctx);
    if (has_puppet_mesh && scene_object_id != 0 && ctx.scene.scene_tree) {
        if (SceneTreeNode* node = ctx.scene.scene_tree->find(scene_object_id)) {
            std::unordered_map<std::string, wallpaper_engine::PuppetMatrix> attachments;
            puppet_pose.attachmentTransforms(puppet, puppet_layers, attachments);
            node->attachment_transforms.clear();
            for (const auto& [name, matrix] : attachments) {
                std::array<float, 16> values;
                for (size_t i = 0; i < values.size(); ++i) values[i] = matrix.m[i];
                node->attachment_transforms.emplace(name, values);
            }
        }
    }
    if (!render_active) return;
    const int effects_token = gpu_timing_begin_pass("update/effects");
    renderEffectChain(ctx);
    gpu_timing_end_pass(effects_token);
    const int puppet_token = gpu_timing_begin_pass("update/puppet");
    puppet_resolved = has_puppet_mesh && renderPuppet(ctx);
    gpu_timing_end_pass(puppet_token);
}

void ImageLayer::start() {
    if (bound_video_decoder) bound_video_decoder->start();
}

void ImageLayer::stop() {
    if (bound_video_decoder) bound_video_decoder->stop();
}

void ImageLayer::pause() {
    if (bound_video_decoder) bound_video_decoder->pause();
}

void ImageLayer::resume() {
    if (bound_video_decoder) bound_video_decoder->resume();
}

bool ImageLayer::requiresSceneColor() const {
    return copy_background || color_blend_mode != 0;
}
