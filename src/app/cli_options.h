#ifndef CLI_OPTIONS_H
#define CLI_OPTIONS_H

#include <string>
#include <utility>
#include <vector>

#include "shared/core/antialias.h"
#include "shared/core/downscale.h"
#include "shared/core/logger.h"
#include "shared/core/resolution.h"
#include "capture/capture_options.h"
#include "shared/graphics/diagnostics/diagnostic_config.h"
#include "wallpaper/web/web_options.h"

struct WindowGeometry {
    bool set = false;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};
// Parses "XxYxWxH". X and Y may be negative; W and H must be positive.
bool parseWindowGeometry(const std::string& text, WindowGeometry& out);

struct TransitionOptions {
    std::string effect;   // --transition
    std::string mode;     // --transition-mode
    int duration_ms = 0;  // --transition-duration
};

// Parallax settings, resolved from config.json. Zero keeps the scene/default value.
struct ParallaxOptions {
    float smoothing = 0.0f;  // parallax_smoothing: response time, overrides the scene
    float scale = 0.0f;      // parallax_scale: particle parallax multiplier
};

// Where a resolved option value came from: CLI flag, config.json, or the table default.
enum class OptionSource { Cli, Config, Default };

struct ResolvedOption {
    std::string key;
    std::string value;
    OptionSource source = OptionSource::Default;
};

struct CliOptions {
    std::string wallpaper_arg;
    bool pkg_flag = false;
    bool sandbox = false;
    bool extract_only = false;
    std::string extract_dir;
    bool has_extract_dir = false;
    std::string gpu;
    bool list_gpus = false;
    bool no_audio = false;  // audio fully off (--no-ui, capture runs)
    bool silent = false;    // output muted; the spectrum still runs
    bool no_audio_processing = false;
    bool list_audio_devices = false;
    std::string audio_device;  // empty = not set
    bool video_ram = false;
    float intro_zoom = 1.0f;
    float intro_duration = 4.0f;
    resolution::Setting resolution;  // --resolution
    antialias::Mode antialias = antialias::Mode::Off;      // --antialias
    downscale::Method downscale = downscale::Method::Auto;  // --downscale
    WindowGeometry window;                                 // --window XxYxWxH
    bool performance_profile = false;
    bool script_profile = false;  // log the most expensive scripts every few seconds
    bool no_ui = false;
    DiagnosticOptions diagnostics;
    capture::CaptureOptions capture;  // --capture*, --screenshot
    bool cover = false;
    std::string assets_dir;
    int fps_limit = 0;  // 0 = unset: rely on vsync, no software cap
    WebOptions web;
    std::string scaling;
    std::string pointer;  // auto|surface|hyprland|evdev
    std::string clamp;
    std::string screen_root;
    std::string layer;
    std::string backend = "auto";  // --backend: auto|layer-shell|gnome|window
    std::string layer_size;
    std::string layer_anchor;
    TransitionOptions transition;
    ParallaxOptions parallax;
    bool no_control = false;
    bool toggle_debug_ui = false;
    bool help = false;
    bool whoareyou = false;
    bool version = false;                    // --version
    bool list_outputs = false;               // --list-outputs
    bool list_transitions = false;           // --list-transitions
    bool list_properties = false;            // --list-properties
    bool disable_parallax = false;           // --disable-parallax
    bool disable_mouse = false;              // --disable-mouse
    std::string config_path;                 // --config
    log_level_t log_level = LOG_LEVEL_INFO;  // --log-level, --quiet
    float volume = 100.0f;                   // --volume master percent
    bool has_volume = false;
    bool particle_debug_bounds = false;
    bool particle_debug_velocity = false;
    float particle_debug_velocity_scale = 0.0f;
    int particle_debug_max_particles = 0;
    std::vector<std::pair<std::string, std::string>> set_properties;

    std::vector<ResolvedOption> resolved;
    const ResolvedOption* findResolved(const char* key) const;
    void logResolvedOptions() const;

    static CliOptions parse(int argc, char* argv[]);
};

#endif  // CLI_OPTIONS_H
