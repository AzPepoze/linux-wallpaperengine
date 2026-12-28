#include "app/frame_loop.h"

#include <algorithm>
#include <chrono>
#include <thread>

#include "app/frame_rate.h"
#include "app/platform/pointer/global_pointer.h"
#include "capture/capture_session.h"
#include "shared/audio/audio_engine.h"
#include "shared/core/build_config.h"
#include "shared/core/logger.h"
#include "shared/graphics/backend/gpu_timing.h"
#include "shared/graphics/backend/performance_profile.h"
#include "shared/graphics/backend/surface.h"
#include "shared/graphics/pointer_state.h"
#include "shared/media/media_thumbnail_texture.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_time.h"
#include "wallpaper/2d/camera/parallax.h"
#include "wallpaper/2d/input/pointer_input.h"
#include "wallpaper/2d/scene_2d_wallpaper.h"
#include "wallpaper/2d/script/media_events.h"
#include "wallpaper/2d/script/script_engine.h"

#if DEBUG_BUILD
#include "shared/graphics/diagnostics/render_diagnostics.h"
#include "ui/debugger.h"
#include "util/sokol_imgui.h"
#endif

// Frozen frames sleep this long between control socket polls.
constexpr int kFrozenPollMs = 100;

// main.cpp: true for headless capture runs, which never skip a frame.
extern "C" bool lwe_headless_requested();

static Scene2DRuntime* activeRuntime(WallpaperManager& mgr) {
    auto* s2d = dynamic_cast<Scene2DWallpaper*>(mgr.getActiveWallpaper());
    return s2d ? s2d->getRuntime() : nullptr;
}

// Keeps the pointer position up to date while the cursor is off the wallpaper surface.
static void updateGlobalPointer(EngineContext& ctx) {
    if (ctx.disable_mouse) return;
    static GlobalPointer global_pointer;
    static bool opened = false;
    if (!opened) {
        global_pointer.open(ctx.pointer_output, ctx.pointer_source);
        opened = true;
    }
    const float width = (float)surface::width();
    const float height = (float)surface::height();
    if (width <= 0.0f || height <= 0.0f) return;

    OutputPointer current;
    if (ctx.input.mouse_position_valid) {
        current.x = std::clamp(ctx.input.mouse_x / width, 0.0f, 1.0f);
        current.y = std::clamp(ctx.input.mouse_y / height, 0.0f, 1.0f);
        current.inside = true;
    }
    const OutputPointer next = global_pointer.poll(current, ctx.input.pointer_over_surface, width, height);
    ctx.input.pointer_source = global_pointer.source();
    if (!next.inside) return;
    ctx.input.mouse_x = next.x * width;
    ctx.input.mouse_y = next.y * height;
    ctx.input.mouse_position_valid = true;
}

// True once per change of the output size, so a resize while paused gets one fresh frame.
static bool outputResized() {
    static int width = -1;
    static int height = -1;
    const bool changed = surface::width() != width || surface::height() != height;
    width = surface::width();
    height = surface::height();
    return changed;
}

// Frozen frames are skipped unless a redraw is due; capture runs never skip.
static bool skipFrozenFrame(WallpaperManager& mgr) {
    if (lwe_headless_requested() || !mgr.frozen()) return false;
    return !mgr.takeRedraw();
}

// Frozen redraws and the first frame after a resume advance no time.
static float frameStepSeconds(WallpaperManager& mgr) {
    const bool resume_frame = mgr.takeResumeFrame();
    if (resume_frame || mgr.frozen()) return 0.0f;
    return (float)surface::frameDuration();
}

static void updateFrame(EngineContext& ctx, WallpaperManager& mgr, Scene2DRuntime* runtime, float dt) {
#if DEBUG_BUILD
    if (ctx.runtime_mode == RuntimeMode::Sandbox && runtime) {
        const SandboxPreviewRect preview_rect = Debugger::sandboxPreviewRect();
        if (preview_rect.width > 0 && preview_rect.height > 0) {
            runtime->setOutputViewport(preview_rect.x, preview_rect.y, preview_rect.width, preview_rect.height);
        } else {
            runtime->resetOutputViewport();
        }
    }
#endif
    if (runtime) runtime->updateViewport();
    updateGlobalPointer(ctx);

    if (runtime && ctx.input.mouse_position_valid) {
        float mouse_x = ctx.input.mouse_x;
        if (ctx.scene.scaling_mode == SCALING_STRETCH && surface::width() > 0)
            mouse_x *= ctx.renderer.view_width / (float)surface::width();
        const WorldPoint world = screenToWorld(mouse_x, ctx.input.mouse_y, ctx.scene.offset_x, ctx.scene.offset_y,
                                               ctx.scene.render_scale, ctx.scene.scene_h);
        ctx.input.mouse_world_x = world.x;
        ctx.input.mouse_world_y = world.y;
    }

    if (ctx.input.mouse_position_valid && surface::width() > 0 && surface::height() > 0) {
        const float nx = std::clamp(ctx.input.mouse_x / (float)surface::width(), 0.0f, 1.0f);
        const float ny = std::clamp(ctx.input.mouse_y / (float)surface::height(), 0.0f, 1.0f);
        // Start the ripple's pointer ray at the current spot, not a stale origin.
        if (g_shader_pointer.valid) {
            g_shader_pointer.last_x = g_shader_pointer.x;
            g_shader_pointer.last_y = g_shader_pointer.y;
        } else {
            g_shader_pointer.last_x = nx;
            g_shader_pointer.last_y = ny;
        }
        g_shader_pointer.x = nx;
        g_shader_pointer.y = ny;
        g_shader_pointer.valid = true;
    } else {
        g_shader_pointer.last_x = g_shader_pointer.x;
        g_shader_pointer.last_y = g_shader_pointer.y;
        g_shader_pointer.valid = false;
    }
    g_shader_pointer.pressed = ctx.input.left_down() ? 1.0f : 0.0f;

    // Rebuilt every frame: inspector edits are runtime-only.
    ctx.pass_action.colors[0].load_action =
        ctx.scene.general.clear_enabled ? SG_LOADACTION_CLEAR : SG_LOADACTION_DONTCARE;
    ctx.pass_action.colors[0].clear_value = {ctx.scene.general.clear_color[0], ctx.scene.general.clear_color[1],
                                             ctx.scene.general.clear_color[2], ctx.scene.general.clear_color[3]};
    ctx.frametime = dt;
    ctx.time += dt;
    AudioEngine::instance().update(dt);
    {
        const AudioEngine::Spectrum& spectrum = AudioEngine::instance().spectrum();
        ScriptEngine& scripts = ScriptEngine::instance();
        scripts.setActiveScope(ctx.scene.scripts);
        scripts.setAudioBands(16, spectrum.bands16_left, spectrum.bands16_right);
        scripts.setAudioBands(32, spectrum.bands32_left, spectrum.bands32_right);
        scripts.setAudioBands(64, spectrum.bands64_left, spectrum.bands64_right);
        scripts.beginFrame(dt, ctx.time, ctx.scene.scene_w, ctx.scene.scene_h, (float)surface::width(),
                           (float)surface::height());
    }

    static wallpaper_engine::MediaScriptBridge media_bridge;
    static bool media_fallback_configured = false;
    if (!media_fallback_configured) {
        // WE ships this placeholder for media integrations with no album art.
        char fallback_path[1024] = {};
        if (ctx.asset_mgr->resolvePath("materials/util/webthumbnailfallback.png", fallback_path,
                                       sizeof(fallback_path))) {
            wallpaper_engine::setMediaThumbnailFallbackImage(fallback_path);
            media_fallback_configured = true;
        }
    }
    auto& thumbnail_texture = wallpaper_engine::MediaThumbnailTexture::instance();
    media_bridge.update(thumbnail_texture.inUse(), [&](const wallpaper_engine::ThumbnailColors& thumbnail) {
        thumbnail_texture.setThumbnail(thumbnail);
    });
    const int thumbnail_token = gpu_timing_begin_pass("update/thumbnail");
    thumbnail_texture.flush();
    gpu_timing_end_pass(thumbnail_token);

    const int video_token = gpu_timing_begin_pass("update/video");
    ctx.asset_mgr->updateVideoTextures(dt, ctx.scene.layers);
    gpu_timing_end_pass(video_token);

    parallax_update(ctx, dt, surface::width(), surface::height());

    const int layers_token = gpu_timing_begin_pass("update/layers");
    mgr.update(dt, ctx);
    gpu_timing_end_pass(layers_token);
}

#if DEBUG_BUILD
static void recordFrameProfile(EngineContext& ctx, uint64_t frame_start) {
    ctx.profiler.frame_ms = stm_ms(stm_since(frame_start));
    ctx.profiler.draw_calls = ctx.renderer.draw_calls;
    ctx.profiler.frame_index++;

    if (ctx.profiler.frame_index == 1) {
        ctx.profiler.frame_avg_ms = ctx.profiler.frame_ms;
    } else {
        ctx.profiler.frame_avg_ms += (ctx.profiler.frame_ms - ctx.profiler.frame_avg_ms) * 0.05;
    }
    if (ctx.profiler.frame_ms > ctx.profiler.frame_peak_ms) ctx.profiler.frame_peak_ms = ctx.profiler.frame_ms;

    ctx.profiler.sample_timer += ctx.profiler.frame_ms * 0.001;
    if (ctx.profiler.sample_timer >= ctx.profiler.sample_interval) {
        ctx.profiler.sample_timer = 0.0;
        ctx.profiler.frame_history[ctx.profiler.history_offset] = static_cast<float>(ctx.profiler.frame_ms);
        ctx.profiler.update_history[ctx.profiler.history_offset] = static_cast<float>(ctx.profiler.update_ms);
        ctx.profiler.render_history[ctx.profiler.history_offset] = static_cast<float>(ctx.profiler.render_ms);
        ctx.profiler.ui_history[ctx.profiler.history_offset] = static_cast<float>(ctx.profiler.ui_ms);
        ctx.profiler.history_offset = (ctx.profiler.history_offset + 1) % profiler_stats_t::HISTORY_SIZE;
    }
}
#endif

void runFrame(EngineContext& ctx, WallpaperManager& mgr) {
#if DEBUG_BUILD
    const uint64_t frame_start = stm_now();
#endif
    const uint64_t profile_cpu_start = ctx.performance_profile ? stm_now() : 0;
    ctx.renderer.draw_calls = 0;

    // Presented rate from the previous loop iteration (frame build + present).
    static frame_rate::Meter frame_meter;
    const double presented_dt = surface::frameDuration();
    frame_meter.tick(presented_dt);
    if (ctx.performance_profile) performance_profile::beginFrame(presented_dt);
    ctx.profiler.measured_fps = frame_meter.fps();

    // Replacement work starts and polls without blocking; commit happens at a frame boundary.
    mgr.pollControl(ctx);
    mgr.freezeIfSettled();
    if (outputResized() && mgr.paused()) mgr.requestRedraw();
    if (skipFrozenFrame(mgr)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(kFrozenPollMs));
        return;
    }
    const bool pending = mgr.hasPendingWork();
    const float dt = frameStepSeconds(mgr);
    mgr.beginPendingSwitch(ctx);
    if (pending && mgr.paused()) mgr.requestRedraw();

#if DEBUG_BUILD
    const uint64_t update_start = stm_now();
#endif

    Scene2DRuntime* runtime = activeRuntime(mgr);
    if (ctx.performance_profile) performance_profile::beginRender();
    const int update_token = gpu_timing_begin_pass("update");
    updateFrame(ctx, mgr, runtime, dt);
    capture::prepareFrameCapture(ctx.time, ctx.profiler.frame_index);
#if DEBUG_BUILD
    if (capture::captureDumpThisFrame()) RenderDiagnostics::instance().beginShot(capture::currentShotDir(), ctx);
#endif
    mgr.updateTransition(dt);
    gpu_timing_end_pass(update_token);
    // Continue mode steps the outgoing instance before the incoming one draws.
    if (mgr.isTransitioning()) mgr.stepOutgoingForTransition(ctx, dt);
    if (runtime && mgr.isTransitioning())
        runtime->setForceOffscreen(true);
    else if (runtime)
        runtime->setForceOffscreen(false);

#if DEBUG_BUILD
    ctx.profiler.update_ms = stm_ms(stm_since(update_start));
    const uint64_t render_start = stm_now();
#endif

    const bool offscreen_composition =
        runtime ? (runtime->requiresOffscreenComposition() || mgr.isTransitioning()) : false;
    const int offscreen_token = gpu_timing_begin_pass("scene/offscreen");
    if (offscreen_composition && runtime) runtime->draw();
    gpu_timing_end_pass(offscreen_token);

#if DEBUG_BUILD
    // Captured before the swapchain pass, which cannot be nested.
    if (mgr.isTransitioning() && RenderDiagnostics::instance().isCapturingFrame()) mgr.captureTransitionStage(ctx);
#endif

    sg_pass pass = {};
    pass.action = ctx.pass_action;
    if (surface::hasSwapchain()) {
        const uint64_t acquire_start = ctx.performance_profile ? stm_now() : 0;
        pass.swapchain = surface::acquireSwapchain();
        if (ctx.performance_profile) performance_profile::recordAcquire(stm_ms(stm_since(acquire_start)));
    } else {
        pass.attachments = surface::offscreenAttachments();
    }
    const int clear_token = gpu_timing_begin_pass("swapchain/clear");
    sg_begin_pass(&pass);
    gpu_timing_end_pass(clear_token);

    const int present_token = gpu_timing_begin_pass(offscreen_composition ? "present/scene" : "scene/direct");
    if (offscreen_composition && runtime)
        runtime->present();
    else if (runtime)
        runtime->draw();
    gpu_timing_end_pass(present_token);

    const int transition_token = gpu_timing_begin_pass("transition");
    if (mgr.isTransitioning()) mgr.compositeTransition(ctx);
    gpu_timing_end_pass(transition_token);

    if (runtime) runtime->drawParticleDiagnostics();

#if DEBUG_BUILD
    ctx.profiler.render_ms = stm_ms(stm_since(render_start));

    const uint64_t ui_start = stm_now();
    const int ui_token = gpu_timing_begin_pass("ui/debugger");
    Debugger::draw(ctx);
    gpu_timing_end_pass(ui_token);
    ctx.profiler.ui_ms = stm_ms(stm_since(ui_start));
#endif

    sg_end_pass();
    if (ctx.performance_profile) performance_profile::endRender();
    sg_commit();
#if DEBUG_BUILD
    RenderDiagnostics::instance().onFrameEnd(ctx.profiler.frame_index, ctx);
#endif
    capture::onFrameComplete(ctx.time, ctx.profiler.frame_index, surface::offscreenColor());
    if (ctx.performance_profile) performance_profile::recordCpuFrame(stm_ms(stm_since(profile_cpu_start)));

#if DEBUG_BUILD
    recordFrameProfile(ctx, frame_start);
#endif
}

static bool isMouseEvent(const sapp_event* e) {
    switch (e->type) {
        case SAPP_EVENTTYPE_MOUSE_DOWN:
        case SAPP_EVENTTYPE_MOUSE_UP:
        case SAPP_EVENTTYPE_MOUSE_SCROLL:
        case SAPP_EVENTTYPE_MOUSE_MOVE:
        case SAPP_EVENTTYPE_MOUSE_ENTER:
        case SAPP_EVENTTYPE_MOUSE_LEAVE:
            return true;
        default:
            return false;
    }
}

void handleAppEvent(const sapp_event* e, EngineContext& ctx, WallpaperManager& mgr) {
    if (ctx.disable_mouse && isMouseEvent(e)) {
#if DEBUG_BUILD
        // The debug panel still takes the mouse; the wallpaper does not.
        simgui_handle_event(e);
#endif
        return;
    }
    if (e->type == SAPP_EVENTTYPE_MOUSE_ENTER) {
        ctx.input.pointer_over_surface = true;
    } else if (e->type == SAPP_EVENTTYPE_MOUSE_LEAVE) {
        ctx.input.pointer_over_surface = false;
    } else if (e->type == SAPP_EVENTTYPE_MOUSE_MOVE) {
        ctx.input.mouse_x = e->mouse_x;
        ctx.input.mouse_y = e->mouse_y;
        ctx.input.mouse_position_valid = true;
        ctx.input.pointer_over_surface = true;
    } else if (e->type == SAPP_EVENTTYPE_MOUSE_DOWN || e->type == SAPP_EVENTTYPE_MOUSE_UP) {
        if (e->mouse_button <= SAPP_MOUSEBUTTON_MIDDLE) {
            const uint8_t bit = static_cast<uint8_t>(1u << e->mouse_button);
            if (e->type == SAPP_EVENTTYPE_MOUSE_DOWN)
                ctx.input.buttons |= bit;
            else
                ctx.input.buttons &= static_cast<uint8_t>(~bit);
        }
    } else if (e->type == SAPP_EVENTTYPE_MOUSE_LEAVE) {
        ctx.input.mouse_position_valid = false;
    } else if (e->type == SAPP_EVENTTYPE_QUIT_REQUESTED) {
        LOG_I("[APP] Received quit request from window/system");
    } else if (e->type == SAPP_EVENTTYPE_RESIZED) {
        LOG_I("[APP] Window resized: window=%dx%d, framebuffer=%dx%d", e->window_width, e->window_height,
              e->framebuffer_width, e->framebuffer_height);
        if (mgr.paused()) mgr.requestRedraw();
    } else if (e->type == SAPP_EVENTTYPE_SUSPENDED || e->type == SAPP_EVENTTYPE_ICONIFIED) {
        LOG_I("[APP] Application %s", e->type == SAPP_EVENTTYPE_SUSPENDED ? "suspended" : "iconified");
        mgr.pause();
    } else if (e->type == SAPP_EVENTTYPE_RESUMED || e->type == SAPP_EVENTTYPE_RESTORED) {
        LOG_I("[APP] Application %s", e->type == SAPP_EVENTTYPE_RESUMED ? "resumed" : "restored");
        mgr.resume();
    }

    mgr.handleInput(e, ctx);

#if DEBUG_BUILD
    if (e->type == SAPP_EVENTTYPE_KEY_DOWN && e->key_code == SAPP_KEYCODE_F8) {
        ctx.debug.show_ui = !ctx.debug.show_ui;
        return;
    }
    if (simgui_handle_event(e)) return;
#endif
}
