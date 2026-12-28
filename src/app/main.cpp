#define SOKOL_VULKAN
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <unistd.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "app/cli_args.h"
#include "app/cli_json.h"
#include "app/cli_options.h"
#include "app/control/control_client.h"
#include "app/control/control_command.h"
#include "app/control/control_endpoint.h"
#include "app/control/control_server.h"
#include "app/frame_limiter.h"
#include "app/frame_loop.h"
#include "app/frame_rate.h"
#include "app/identity.h"
#include "app/package_extractor.h"
#include "app/platform/backend_select.h"
#include "app/platform/gnome_extension.h"
#include "app/platform/headless/headless_runner.h"
#include "app/platform/headless/headless_surface.h"
#include "app/platform/layer_backend.h"
#include "app/platform/pointer/pointer_source.h"
#include "app/platform/x11_desktop/x11_desktop.h"
#include "app/signals.h"
#include "capture/capture_session.h"
#include "shared/assets/media/media_source.h"
#include "shared/assets/media/prepared_video_device.h"
#include "shared/assets/shared_assets.h"
#include "shared/audio/audio_engine.h"
#include "shared/core/build_config.h"
#include "shared/core/debug_mode.h"
#include "shared/core/engine_context.h"
#include "shared/core/logger.h"
#include "shared/core/phase_timer.h"
#include "shared/core/plugin.h"
#include "shared/core/user_message.h"
#include "shared/core/utils.h"
#include "shared/graphics/backend/gpu_device_manager.h"
#include "shared/graphics/backend/performance_profile.h"
#include "shared/graphics/backend/sokol/sokol_log_bridge.h"
#include "shared/graphics/backend/sokol/sokol_sync.h"
#include "shared/graphics/backend/surface.h"
#include "shared/graphics/diagnostics/render_diagnostics.h"
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "sokol_time.h"
#include "ui/debugger.h"
#include "util/sokol_imgui.h"
#include "wallpaper/2d/camera/parallax.h"
#include "wallpaper/2d/scene_2d_wallpaper.h"
#include "wallpaper/2d/script/script_engine.h"
#include "wallpaper/project_info.h"
#include "wallpaper/property_listing.h"
#include "wallpaper/transition/transition_catalog.h"
#include "wallpaper/wallpaper_loader.h"
#include "wallpaper/wallpaper_manager.h"
#include "wallpaper/web/web_renderer_process.h"

namespace {
WallpaperManager wallpaper_mgr;
CliOptions cli;
WallpaperSource wallpaper_source;
ControlServer control_server;
}  // namespace

static EngineContext ctx;
static bool layer_active = false;
// Set when an X11 desktop window stands in for the layer surface; init() places that window.
static std::string x11_desktop_output;
static std::string x11_desktop_title;
// Set when the fullscreen window stands in for the desktop background on GNOME; the shell extension clones it.
static bool gnome_window_mode = false;
static std::string gnome_desktop_title;

static AssetManager asset_manager;
static SharedAssets shared_assets;

static bool loadSandboxPreviewScene(const char* scene_path) {
    if (!scene_path) return false;

    char scene_directory[1024] = {};
    strncpy(scene_directory, scene_path, sizeof(scene_directory) - 1);
    char* separator = strrchr(scene_directory, '/');
    if (!separator) return false;
    *separator = '\0';
    return wallpaper_mgr.load(scene_directory, ctx);
}

static void logActiveGpu() {
    const auto& active_gpu = GpuDeviceManager::instance().getSelectedGpu();
    LOG_I("[GPU] Active GPU [%u]: %s (%s, PCI: %s, DRM: %s)", active_gpu.index, active_gpu.name.c_str(),
          active_gpu.device_type.c_str(), active_gpu.pci_bus_id.empty() ? "N/A" : active_gpu.pci_bus_id.c_str(),
          active_gpu.drm_render_node.empty() ? "N/A" : active_gpu.drm_render_node.c_str());
}

static void initAudio() {
    if (cli.audio.no_audio) {
        LOG_TAG_I("AUDIO", "audio disabled");
        AudioEngine::instance().setAudioDisabled(true);
        return;
    }
    AudioEngine::Options options;
    options.device = cli.audio.audio_device;
    options.capture = !cli.audio.no_audio_processing;
    AudioEngine::instance().init(options);
    if (cli.audio.silent) {
        AudioEngine::instance().setMasterVolume(0.0f);
    } else if (cli.audio.has_volume) {
        AudioEngine::instance().setMasterVolume(cli.audio.volume / 100.0f);
    }
}

static void initGraphics() {
    sg_desc s_desc = {};
    s_desc.environment = surface::environment();
    s_desc.logger.func = sokolLogBridge;
    s_desc.buffer_pool_size = 2048;
    s_desc.image_pool_size = 2048;
    s_desc.view_pool_size = 4096;
    s_desc.shader_pool_size = 1024;
    s_desc.pipeline_pool_size = 1024;
    s_desc.uniform_buffer_size = 64 * 1024 * 1024;
    s_desc.vulkan.descriptor_buffer_size = 64 * 1024 * 1024;
    s_desc.vulkan.stream_staging_buffer_size = 64 * 1024 * 1024;
    sg_setup(&s_desc);
}

static void applyCliToContext() {
    ctx.pass_action.colors[0].load_action = SG_LOADACTION_CLEAR;
    ctx.pass_action.colors[0].clear_value = {0.0f, 0.0f, 0.0f, 1.0f};

    ctx.debug.show_ui = lwe::debug::enabled() && !cli.no_ui;
    ctx.debug.selected_object = -1;
    ctx.scene.scaling_mode =
        (cli.graphics.cover || cli.graphics.scaling == Scaling::Default || cli.graphics.scaling == Scaling::Fill)
            ? SCALING_COVER
            : SCALING_FIT;
    if (!cli.graphics.cover && cli.graphics.scaling == Scaling::Stretch) ctx.scene.scaling_mode = SCALING_STRETCH;
    if (layer_active || gnome_window_mode) ctx.debug.show_ui = false;
    ctx.debug.particle_debug_bounds = cli.particles.debug_bounds;
    ctx.debug.particle_debug_velocity = cli.particles.debug_velocity;
    if (cli.particles.debug_velocity_scale > 0.0f)
        ctx.debug.particle_debug_velocity_scale = cli.particles.debug_velocity_scale;
    if (cli.particles.max_particles > 0) ctx.debug.particle_debug_max_particles = cli.particles.max_particles;

    ctx.performance_profile = cli.graphics.performance_profile;
    ctx.intro_zoom = cli.graphics.intro_zoom;
    ctx.intro_duration = cli.graphics.intro_duration;
    ctx.resolution = cli.graphics.resolution;
    ctx.antialias = cli.graphics.antialias;
    ctx.downscale = cli.graphics.downscale;
    ctx.parallax_smoothing = cli.parallax.smoothing;
    ctx.parallax_scale = cli.parallax.scale;
    ctx.disable_parallax = cli.graphics.disable_parallax;
    ctx.disable_mouse = cli.graphics.disable_mouse;
    ctx.fps_limit = cli.graphics.fps_limit;

    int transition = 0;
    int transition_duration = cli.transition.duration_ms;
    std::string transition_error;
    if (!lwe::transition::resolveTransitionSetting(cli.transition.effect, transition, transition_duration,
                                                   transition_error))
        LOG_W("[CONTROL] %s; using fade", transition_error.c_str());
    TransitionConfig transition_config;
    transition_config.selection = transition;
    transition_config.duration_ms = transition_duration;
    bool continue_previous = false;
    std::string transition_mode_error;
    if (!lwe::transition::resolveTransitionModeSetting(cli.transition.mode, continue_previous, transition_mode_error))
        LOG_W("[CONTROL] %s; using freeze", transition_mode_error.c_str());
    transition_config.continue_previous = continue_previous;
    wallpaper_mgr.setTransitionConfig(transition_config);

    const frame_rate::Policy web_policy = frame_rate::policyFor(cli.graphics.fps_limit);
    ctx.web = cli.web;
    ctx.web.render_fps = web_policy.software_limit > 0 ? web_policy.software_limit : 60;
}

static void loadInitialWallpaper() {
    if (isVideoFile(ctx.wallpaper_path)) {
        wallpaper_mgr.load(ctx.wallpaper_path, ctx);
        return;
    }
    strcpy(ctx.asset_root, "extracted");
    std::string asset_root;
    {
        PhaseTimer timer("package mount / extract");
        asset_root = prepareAssetRoot(wallpaper_source);
    }
    strncpy(ctx.asset_root, asset_root.c_str(), sizeof(ctx.asset_root) - 1);
    wallpaper_mgr.load(ctx.asset_root, ctx);
}

static std::unique_ptr<capture::CaptureSession> capture_session;

static void startCaptureSession() {
    if (!cli.capture.enabled) return;
    const std::string name = std::filesystem::path(ctx.wallpaper_path).filename().string();
    capture_session = std::make_unique<capture::CaptureSession>(cli.capture, name);
    capture::setActiveSession(capture_session.get());
}

static void stopCaptureSession() {
    capture::setActiveSession(nullptr);
    capture_session.reset();
}

// Exits with the one error that lists every place the engine was looked for.
static void resolveEngineRoot() {
    std::string engine_path;
    std::vector<std::string> searched;
    if (find_engine_path(cli.wallpaper.assets_dir, engine_path, searched)) {
        strncpy(ctx.engine_path, engine_path.c_str(), sizeof(ctx.engine_path) - 1);
        ctx.engine_path[sizeof(ctx.engine_path) - 1] = '\0';
        return;
    }
    LOG_E("%s", userMessage("Wallpaper Engine assets not found.", "Point to your Wallpaper Engine install with one of:",
                            {"--assets-dir <path>", "WALLPAPER_ENGINE_PATH=<path>",
                             "\"engine_path\": \"<path>\" in config.json"},
                            kSearchedTitle, displayPaths(searched))
                    .c_str());
    exit(EXIT_FAILURE);
}

// Stops before the window opens when the wallpaper folder cannot load; canLoad logs the reason.
static void requireLoadableWallpaper() {
    if (wallpaper_source.path.empty() || wallpaper_source.is_pkg) return;
    if (WallpaperLoader::canLoad(ProjectInfo::detect(wallpaper_source.path))) return;
    exit(EXIT_FAILURE);
}

static void init(void) {
#if DEBUG_BUILD
    // Names this debug build's process so its GPU faults are identifiable in kernel logs.
    prctl(PR_SET_NAME, "lwe-debug-repo", 0, 0, 0);
#endif
    installSignalHandlers();
#if LWE_WEB
    web_renderer::startProbe();
#endif
    stm_setup();
    logActiveGpu();

    ctx.asset_mgr = &asset_manager;
    asset_manager.setDownscaleMethod(ctx.downscale);
    shared_assets.engine_path = ctx.engine_path;
    shared_assets.engine_provider = std::make_unique<EngineAssetProvider>(ctx.engine_path);
    shared_assets.internal_provider = std::make_unique<InternalAssetProvider>();
    shared_assets.decode_cache = std::make_unique<TextureDecodeCache>();
    ctx.asset_mgr->attachShared(&shared_assets);
    wallpaper_mgr.setSharedAssets(&shared_assets);

    wallpaper_engine::setVideoLoadInRam(cli.graphics.video_ram);
    ScriptEngine::instance().setProfiling(cli.graphics.script_profile);
    {
        PhaseTimer timer("audio init");
        initAudio();
    }
    if (lwe::debug::enabled()) RenderDiagnostics::instance().init(cli.diagnostics);
    {
        PhaseTimer timer("graphics init");
        initGraphics();
    }
    if (lwe::debug::enabled()) Debugger::init();
    applyCliToContext();
    performance_profile::initialize(ctx.performance_profile);

    if (lwe::debug::enabled() && ctx.runtime_mode == RuntimeMode::Sandbox) {
        Debugger::startSandbox(ctx, loadSandboxPreviewScene);
        LOG_I("Wallpaper Engine sandbox initialized");
        return;
    }

    if (ctx.wallpaper_path[0] != '\0') {
        PhaseTimer timer("wallpaper load (total)");
        loadInitialWallpaper();
    }
    releasePreparedVideoDevice();
    startCaptureSession();
    if (!x11_desktop_output.empty() && !x11PlaceDesktopWindow(x11_desktop_title, x11_desktop_output))
        LOG_TAG_W("X11", "could not make the window a desktop window on %s", x11_desktop_output.c_str());
    LOG_I("Linux Wallpaper Engine Initialized");
}

static void frame(void) {
    runFrame(ctx, wallpaper_mgr);
    const frame_rate::Policy policy = frame_rate::policyFor(ctx.fps_limit);
    if (policy.software_limit > 0) limitFrameRate(policy.software_limit);
}

static void event(const sapp_event* e) {
    handleAppEvent(e, ctx, wallpaper_mgr);
}

static void cleanup(void) {
    LOG_I("[APP] Shutting down");
    control_server.close();
    lwe_vk_wait_idle();
    performance_profile::shutdown();

    if (lwe::debug::enabled()) RenderDiagnostics::instance().shutdown(terminationRequested());

    stopCaptureSession();
    wallpaper_mgr.clear(ctx);
    wallpaper_mgr.shutdownTransition();
    AudioEngine::instance().shutdown();
    renderer_cleanup(&ctx.renderer);

    if (lwe::debug::enabled()) simgui_shutdown();

    lwe_vk_wait_idle();
    sg_shutdown();

    LOG_I("[APP] Shutdown complete");
}

static void selectRequestedGpu() {
    GpuDeviceManager::instance().init();
    if (!cli.graphics.gpu.empty() && !GpuDeviceManager::instance().selectGpu(cli.graphics.gpu.c_str())) exit(1);
}

// Listing GPUs reads no Wallpaper Engine files, so it runs before the assets check.
static void listGpus() {
    selectRequestedGpu();
    GpuDeviceManager::instance().printGpuList();
    exit(0);
}

static bool wantsDesktopLayer() {
    return !cli.display.screen_root.empty() || cli.display.layer_set;
}

// Without Wayland there is no layer shell, so a desktop-type X11 window on the output stands in for it.
static bool wantsX11Desktop() {
    return !cli.display.screen_root.empty() && !cli.sandbox && std::getenv("WAYLAND_DISPLAY") == nullptr &&
           std::getenv("DISPLAY") != nullptr;
}

// The control handoff carries the scaling exactly as resolved, so an unset
// scaling stays empty (keep the running wallpaper's) instead of forcing fit.
static std::string scalingRequestText() {
    if (const ResolvedOption* scaling = cli.findResolved("scaling_mode")) return scaling->value;
    return scalingName(cli.graphics.scaling);
}

static const char* layerName(layer_options::Layer layer) {
    switch (layer) {
        case layer_options::Layer::Bottom:
            return "bottom";
        case layer_options::Layer::Top:
            return "top";
        case layer_options::Layer::Overlay:
            return "overlay";
        case layer_options::Layer::Background:
            break;
    }
    return "background";
}

// The Wayland layer backend is a plugin; without it (or outside Wayland) the wallpaper runs in a window.
static bool runDesktopLayerIfPossible() {
    if (!wantsDesktopLayer() || cli.sandbox) return false;
    const auto create =
        reinterpret_cast<CreateLayerBackendFunction>(pluginSymbol("wayland", "lwe_create_layer_backend"));
    LOG_D("[LAYER] plugin entry point %s", create ? "found" : "missing");
    std::unique_ptr<LayerBackend> backend = create ? std::unique_ptr<LayerBackend>(create(cli)) : nullptr;
    if (!backend) {
        LOG_W("%s", userMessage("[LAYER] Desktop layer unavailable; running in a window.", "", {}, "Possible causes:",
                                {"the Wayland layer plugin is missing", "WAYLAND_DISPLAY is not set",
                                 "the compositor has no layer-shell"})
                        .c_str());
        return false;
    }
    layer_active = true;
    LOG_D("[LAYER] starting the layer backend");
    const int code = backend->run({init, frame, event, cleanup});
    backend.reset();
    LOG_I("[APP] layer backend returned %d; exiting", code);
    exit(code);
    return true;
}

// --window sets the windowed size; an output (-r or --layer) always covers its full area.
static void applyWindowGeometry(sapp_desc& desc) {
    if (!cli.display.window.set) return;
    if (wantsDesktopLayer() || gnome_window_mode) {
        LOG_TAG_W("OPTIONS", "--window is ignored when drawing on an output (-r or --layer) or in GNOME window mode");
        return;
    }
    desc.width = cli.display.window.width;
    desc.height = cli.display.window.height;
    LOG_TAG_I("OPTIONS", "window size %dx%d; position %d,%d is not applied", cli.display.window.width,
              cli.display.window.height, cli.display.window.x, cli.display.window.y);
}

// Output names come from the session's plugin: Wayland when there is a Wayland display, else X11.
static int listOutputs() {
    using ListOutputsFunction = bool (*)();
    if (std::getenv("WAYLAND_DISPLAY")) {
        const auto list = reinterpret_cast<ListOutputsFunction>(pluginSymbol("wayland", "lwe_list_outputs"));
        if (list && list()) return EXIT_SUCCESS;
    }
    if (std::getenv("DISPLAY")) {
        const auto list = reinterpret_cast<ListOutputsFunction>(pluginSymbol("x11", "lwe_x11_list_outputs"));
        if (list && list()) return EXIT_SUCCESS;
    }
    fprintf(stderr, "%s\n",
            userMessage("Cannot list outputs: no Wayland or X11 session is reachable.",
                        "Run it where WAYLAND_DISPLAY or DISPLAY is set.", {}, "", {})
                .c_str());
    return EXIT_FAILURE;
}

static void listTransitions() {
    for (int i = 0; i < lwe::transition::effectCount(); ++i) printf("%s\n", lwe::transition::effectByIndex(i)->name);
    printf("none\nrandom\n");
}

static int listProperties() {
    if (wallpaper_source.path.empty() || wallpaper_source.is_pkg) {
        fprintf(stderr, "%s\n",
                userMessage("--list-properties needs a wallpaper folder.",
                            "Pass it first: linux-wallpaperengine <folder> --list-properties", {}, "", {})
                    .c_str());
        return EXIT_FAILURE;
    }
    // Packed scenes (scene.pkg) have no scene.json, so only project.json decides here.
    const ProjectInfo info = ProjectInfo::detect(wallpaper_source.path);
    if (access((info.root + "/project.json").c_str(), F_OK) != 0) {
        fprintf(stderr, "%s\n",
                userMessage("No project.json in " + displayPath(info.root) + ".",
                            "Pass a wallpaper folder that has a project.json.", {}, "", {})
                    .c_str());
        return EXIT_FAILURE;
    }
    printProperties(stdout, WallpaperLoader::prepareProperties(info, cli.wallpaper.set_properties));
    return EXIT_SUCCESS;
}

static control_command::Options controlCommandOptions() {
    control_command::Options options;
    options.pause = cli.control.pause;
    options.resume = cli.control.resume;
    options.toggle_debug_ui = cli.control.toggle_debug_ui;
    options.screen_root = cli.control.target_output;
    options.has_wallpaper = !cli.wallpaper.path.empty();
    return options;
}

// These flags print their result on stdout, so logs are limited to errors while they run.
static bool printsInfoOnly() {
    return cli.info.version || cli.info.help || cli.info.help_json || cli.transition.list_transitions ||
           cli.display.list_outputs || cli.wallpaper.list_properties;
}

// Read by the release and debug entry points to choose the headless loop over a window.
extern "C" bool lwe_headless_requested() {
    return cli.capture.enabled;
}

// A debug-only option without --debug: a required one ends the run, the others are dropped with a warning.
static void checkDebugOnlyOptions(const std::vector<std::string>& args) {
    const std::vector<cli_args::DebugOnlyUse> uses = cli_args::debugOnlyUses(args);
    for (const cli_args::DebugOnlyUse& use : uses) {
        if (!use.stops) continue;
        fprintf(stderr, "%s\n",
                userMessage(use.spelling + " needs --debug", "Add --debug to use it.", {}, "", {}).c_str());
        exit(EXIT_FAILURE);
    }
    for (const cli_args::DebugOnlyUse& use : uses)
        LOG_TAG_W("OPTIONS", "%s needs --debug; ignoring", use.spelling.c_str());
}

// The values --help and --help-json can only know by looking at this machine.
static cli_args::DetectedChoices detectedChoices() {
    GpuDeviceManager::instance().init();
    return {{"gpu", GpuDeviceManager::instance().selectors()}, {"audio_device", AudioEngine::playbackDeviceNames()}};
}

extern "C" sapp_desc lwe_app_descriptor(int argc, char* argv[]) {
    // One malloc arena: parallel loading otherwise leaves a separate heap per worker thread resident.
    mallopt(M_ARENA_MAX, 1);
    cli = CliOptions::parse(argc, argv);
    logger_init(printsInfoOnly() ? LOG_LEVEL_ERROR : cli.info.log_level);
    if (cli.info.help_json) {
        printf("%s\n", cliOptionsJson(lwe::identity::kVersion, detectedChoices()).c_str());
        exit(EXIT_SUCCESS);
    }
    // The GUI reads this line to recognize the engine, so it must come before GPU work and logging.
    if (cli.info.version) {
        printf("linux-wallpaperengine %s (%s)\n", lwe::identity::kVersion, lwe::identity::kImplementation);
        exit(EXIT_SUCCESS);
    }
    if (cli.transition.list_transitions) {
        listTransitions();
        exit(EXIT_SUCCESS);
    }
    if (cli.display.list_outputs) exit(listOutputs());
    if (cli.display.install_gnome_support) exit(ensureGnomeExtension(true) ? EXIT_SUCCESS : EXIT_FAILURE);
    if (cli.info.help) {
        cli_args::printHelp(stdout, detectedChoices());
        exit(EXIT_SUCCESS);
    }
    {
        const std::vector<std::string> args(argv, argv + argc);
        checkDebugOnlyOptions(args);
    }
    const control_command::Options control_options = controlCommandOptions();
    if (control_command::requested(control_options)) exit(control_command::run(control_options));
    if (cli.audio.list_audio_devices) {
        for (const std::string& name : AudioEngine::playbackDeviceNames()) printf("%s\n", name.c_str());
        exit(EXIT_SUCCESS);
    }
    cli.logResolvedOptions();
    {
        const std::vector<std::string> args(argv, argv + argc);
        for (const std::string& option : cli_args::unknownOptions(args))
            LOG_TAG_W("OPTIONS", "ignoring unsupported option '%s'", option.c_str());
    }
    if (!cli.capture.error.empty()) {
        fprintf(stderr, "%s\n", cli.capture.error.c_str());
        exit(EXIT_FAILURE);
    }
    if (cli.graphics.list_gpus) listGpus();
    resolveEngineRoot();
    wallpaper_source = resolveWallpaperSource(cli);
    requireLoadableWallpaper();
    {
        PhaseTimer timer("GPU device selection");
        selectRequestedGpu();
    }

    if (cli.sandbox) ctx.runtime_mode = RuntimeMode::Sandbox;
    ctx.cli_properties = cli.wallpaper.set_properties;
    ctx.pointer_output = cli.display.screen_root;
    ctx.pointer_source = cli.graphics.pointer;
    if (cli.wallpaper.list_properties) exit(listProperties());
    strncpy(ctx.wallpaper_path, wallpaper_source.path.c_str(), sizeof(ctx.wallpaper_path) - 1);
    ctx.is_pkg = wallpaper_source.is_pkg;
    LOG_TAG_I("OPTIONS", "Wallpaper: %s (source: %s)", wallpaper_source.path.c_str(),
              cli.wallpaper.path.empty() ? "config/auto-detection" : "CLI");

    if (cli.wallpaper.extract_only && !wallpaper_source.path.empty()) exit(runExtractOnly(wallpaper_source, cli));

    // Hands a switch to a live instance on this display; runs before any GPU work.
    if (!cli.control.no_control && !cli.sandbox) {
        const std::string key =
            controlKey(cli.display.screen_root, cli.display.layer_set ? layerName(cli.display.layer) : "");
        if (!wallpaper_source.path.empty()) {
            int transition = 0;
            int duration = cli.transition.duration_ms;
            std::string resolve_error;
            lwe::transition::resolveTransitionSetting(cli.transition.effect, transition, duration, resolve_error);

            SwitchRequest request;
            request.path = wallpaper_source.path;
            request.is_pkg = wallpaper_source.is_pkg;
            request.properties = cli.wallpaper.set_properties;
            request.transition = transition;
            request.transition_time_ms = duration;
            request.scaling = cli.graphics.cover ? "fill" : scalingRequestText();
            request.volume = cli.audio.volume;
            request.has_volume = cli.audio.has_volume;
            request.muted = cli.audio.silent;
            request.has_muted = true;
            request.audio_device = cli.audio.audio_device;
            request.audio_processing = !cli.audio.no_audio_processing;
            request.has_audio_processing = true;
            request.fps = cli.graphics.fps_limit;
            request.has_fps = cli.graphics.fps_limit > 0;
            request.disable_mouse = cli.graphics.disable_mouse;
            request.has_disable_mouse = true;
            request.disable_parallax = cli.graphics.disable_parallax;
            request.has_disable_parallax = true;

            bool continue_previous = false;
            std::string mode_error;
            if (!lwe::transition::resolveTransitionModeSetting(cli.transition.mode, continue_previous, mode_error))
                LOG_W("[CONTROL] %s; using freeze", mode_error.c_str());
            request.continue_previous = continue_previous;

            std::string handoff_error;
            if (ControlClient::tryHandoff(key, request, &handoff_error)) {
                LOG_I("[CONTROL] handed off wallpaper switch for %s: %s; exiting", key.c_str(), request.path.c_str());
                exit(0);
            }
            LOG_D("[CONTROL] no live instance on %s (%s)", key.c_str(), handoff_error.c_str());
        }

        control_server.setDebugAllowed(lwe::debug::enabled());
        if (control_server.bind(key)) {
            wallpaper_mgr.setControlServer(&control_server);
        } else {
            LOG_W("[CONTROL] another instance owns %s; running without runtime control", key.c_str());
        }
    }

    if (!wallpaper_source.path.empty() && !cli.sandbox)
        prepareVideoDevice(GpuDeviceManager::instance().getSelectedDrmRenderNode(),
                           [source = wallpaper_source] { return wallpaperHasVideo(source); });

    ensureGnomeExtension(false);

    if (wantsX11Desktop()) {
        LOG_D("[APP] drawing on an X11 desktop window");
        x11_desktop_output = cli.display.screen_root;
        x11_desktop_title = x11DesktopTitle(x11_desktop_output);
    } else {
        LOG_D("[APP] trying the desktop layer");
        const bool layer_shell_ran = runDesktopLayerIfPossible();
        const auto envText = [](const char* name) {
            const char* value = std::getenv(name);
            return value ? std::string(value) : std::string();
        };
        BackendSelectionInput selection;
        selection.requested = cli.display.backend;
        selection.wants_screen = !cli.display.screen_root.empty();
        selection.wants_layer_flag = cli.display.layer_set;
        selection.sandbox = cli.sandbox;
        selection.has_wayland_display = std::getenv("WAYLAND_DISPLAY") != nullptr;
        selection.has_display = std::getenv("DISPLAY") != nullptr;
        selection.layer_shell_ran = layer_shell_ran;
        selection.is_gnome_session =
            isGnomeSessionDesktop(envText("XDG_CURRENT_DESKTOP"), envText("GNOME_DESKTOP_SESSION_ID"));
        if (selectDesktopBackend(selection) == DesktopBackend::Gnome) {
            gnome_window_mode = true;
            gnome_desktop_title = gnomeWindowTitle(cli.display.screen_root, (int)getpid());
            LOG_I("[GNOME] using GNOME extension window '%s'; the lwe-gnome GNOME Shell extension is required "
                  "to show it on the desktop background",
                  gnome_desktop_title.c_str());
        }
    }
    LOG_D("[APP] opening the application window");

    sapp_desc desc = {};
    desc.init_cb = init;
    desc.frame_cb = frame;
    desc.event_cb = event;
    desc.cleanup_cb = cleanup;
    desc.width = 1280;
    desc.height = 720;
    applyWindowGeometry(desc);
    if (gnome_window_mode) {
        desc.window_title = gnome_desktop_title.c_str();
        desc.fullscreen = true;
    } else if (!x11_desktop_title.empty()) {
        desc.window_title = x11_desktop_title.c_str();
    } else {
        desc.window_title =
            ctx.runtime_mode == RuntimeMode::Sandbox ? "Linux Wallpaper Engine Sandbox" : "Linux Wallpaper Engine";
    }
    desc.icon.sokol_default = true;
    desc.logger.func = sokolLogBridge;
    desc.enable_clipboard = true;
    if (lwe_headless_requested()) headless::setSize(cli.capture.width, cli.capture.height, cli.capture.fps);
    return desc;
}
