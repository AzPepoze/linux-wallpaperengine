#ifndef CLI_OPTIONS_H
#define CLI_OPTIONS_H

#include <string>
#include <utility>
#include <vector>

#include "shared/core/antialias.h"
#include "shared/core/downscale.h"
#include "shared/core/logger.h"
#include "shared/core/resolution.h"
#include "app/platform/backend_select.h"
#include "app/platform/layer_options.h"
#include "app/platform/pointer/pointer_source.h"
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

// Where a resolved option value came from: CLI flag, config.json, or the table default.
enum class OptionSource { Cli, Config, Default };

struct ResolvedOption {
    std::string key;
    std::string value;
    OptionSource source = OptionSource::Default;
};

// Wallpaper scaling. Default is the explicit "default" spelling; an unset
// scaling parses to Fit, as it always behaved.
enum class Scaling { Default, Fit, Fill, Stretch };

// Accepts "", "default", "fit", "fill" or "stretch"; false for anything else.
bool parseScaling(const std::string& text, Scaling& out);

const char* scalingName(Scaling scaling);

struct WallpaperOptions {
    std::string path;
    bool pkg_flag = false;
    bool extract_only = false;
    bool has_extract_dir = false;
    std::string extract_dir;
    std::string assets_dir;
    bool list_properties = false;
    std::vector<std::pair<std::string, std::string>> set_properties;
};

struct GraphicsOptions {
    std::string gpu;
    bool list_gpus = false;
    resolution::Setting resolution;  // --resolution
    antialias::Mode antialias = antialias::Mode::Off;      // --antialias
    downscale::Method downscale = downscale::Method::Auto;  // --downscale
    int fps_limit = 0;  // 0 = unset: rely on vsync, no software cap
    Scaling scaling = Scaling::Fit;
    PointerSource pointer = PointerSource::Auto;
    bool cover = false;
    bool video_ram = false;
    bool performance_profile = false;
    bool script_profile = false;  // log the most expensive scripts every few seconds
    bool disable_mouse = false;
    bool disable_parallax = false;
    float intro_zoom = 1.0f;
    float intro_duration = 4.0f;
    std::string clamp;
};

struct DisplayOptions {
    std::string screen_root;
    layer_options::Layer layer = layer_options::Layer::Background;
    bool layer_set = false;  // a valid --layer/config layer was given
    Backend backend = Backend::Auto;
    WindowGeometry window;  // --window XxYxWxH
    bool list_outputs = false;
    bool install_gnome_support = false;  // --install-gnome-support
    std::string layer_size;    // debug builds only
    std::string layer_anchor;  // debug builds only
};

struct TransitionOptions {
    std::string effect;   // --transition
    std::string mode;     // --transition-mode
    int duration_ms = 0;  // --transition-duration
    bool list_transitions = false;
};

// Parallax settings, resolved from config.json. Zero keeps the scene/default value.
struct ParallaxOptions {
    float smoothing = 0.0f;  // parallax_smoothing: response time, overrides the scene
    float scale = 0.0f;      // parallax_scale: particle parallax multiplier
};

struct ControlOptions {
    bool no_control = false;
    bool toggle_debug_ui = false;
    bool pause = false;
    bool resume = false;
    std::string target_output;  // -r from the command line only; empty reaches every wallpaper
};

struct AudioOptions {
    bool silent = false;    // output muted; the spectrum still runs
    bool no_audio = false;  // audio fully off (--no-ui, capture runs)
    bool no_audio_processing = false;
    float volume = 100.0f;  // master percent
    bool has_volume = false;
    std::string audio_device;  // empty = not set
    bool list_audio_devices = false;
};

struct ParticleOptions {
    bool debug_bounds = false;
    bool debug_velocity = false;
    float debug_velocity_scale = 0.0f;
    int max_particles = 0;
};

struct InfoOptions {
    bool help = false;
    bool version = false;       // --version
    bool help_json = false;     // --help-json
    std::string config_path;    // --config
    log_level_t log_level = LOG_LEVEL_INFO;  // --log-level, --quiet
};

struct CliOptions {
    WallpaperOptions wallpaper;
    GraphicsOptions graphics;
    DisplayOptions display;
    TransitionOptions transition;
    ControlOptions control;
    AudioOptions audio;
    ParticleOptions particles;
    InfoOptions info;
    ParallaxOptions parallax;
    WebOptions web;
    DiagnosticOptions diagnostics;
    capture::CaptureOptions capture;  // --capture*, --screenshot
    bool debug = false;               // the debug panel and options are on (--debug, or always in a debug build)
    bool sandbox = false;
    bool no_ui = false;

    std::vector<ResolvedOption> resolved;
    const ResolvedOption* findResolved(const char* key) const;
    void logResolvedOptions() const;

    static CliOptions parse(int argc, char* argv[]);
};

#endif  // CLI_OPTIONS_H
