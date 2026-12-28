#include "app/cli_options.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <climits>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "app/cli_args.h"
#include "app/flag_config.h"
#include "app/platform/layer_options.h"
#include "shared/core/build_config.h"
#include "shared/core/config_candidates.h"
#include "shared/core/debug_mode.h"
#include "shared/core/logger.h"
#include "shared/core/user_message.h"

namespace {
// Every invalid-value message names the flag and points to --help.
std::string invalidValueMessage(const std::string& title, const std::string& flag) {
    return userMessage(title, "Pass a valid " + flag + " (see --help).", {}, "", {});
}

// ============================
// Helpers
// ============================

bool parseStrictInt(const std::string& text, long& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    const long value = strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0') return false;
    out = value;
    return true;
}

bool parseStrictReal(const std::string& text, float& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    const float value = strtof(text.c_str(), &end);
    if (end == text.c_str() || *end != '\0' || !std::isfinite(value)) return false;
    out = value;
    return true;
}

std::string formatReal(float value) {
    char buffer[64];
    snprintf(buffer, sizeof(buffer), "%.6g", static_cast<double>(value));
    return buffer;
}

// A capture run renders with no audio, UI, control socket or pointer input.
void forceCaptureHeadless(CliOptions& opts) {
    opts.audio.no_audio = true;
    opts.no_ui = true;
    opts.control.no_control = true;
    opts.graphics.disable_mouse = true;
}

const char* sourceName(OptionSource source) {
    switch (source) {
        case OptionSource::Cli:
            return "cli";
        case OptionSource::Config:
            return "config";
        case OptionSource::Default:
            break;
    }
    return "default";
}

}  // namespace

bool parseWindowGeometry(const std::string& text, WindowGeometry& out) {
    int values[4] = {};
    const char* cursor = text.c_str();
    for (int i = 0; i < 4; ++i) {
        char* end = nullptr;
        const long value = strtol(cursor, &end, 10);
        if (end == cursor || value < INT_MIN || value > INT_MAX) return false;
        values[i] = (int)value;
        const char separator = i == 3 ? '\0' : 'x';
        if (*end != separator) return false;
        cursor = end + 1;
    }
    if (values[2] <= 0 || values[3] <= 0) return false;
    out = WindowGeometry{true, values[0], values[1], values[2], values[3]};
    return true;
}

bool parseScaling(const std::string& text, Scaling& out) {
    if (text.empty() || text == "fit") {
        out = Scaling::Fit;
    } else if (text == "default") {
        out = Scaling::Default;
    } else if (text == "fill") {
        out = Scaling::Fill;
    } else if (text == "stretch") {
        out = Scaling::Stretch;
    } else {
        return false;
    }
    return true;
}

const char* scalingName(Scaling scaling) {
    switch (scaling) {
        case Scaling::Fit:
            return "fit";
        case Scaling::Fill:
            return "fill";
        case Scaling::Stretch:
            return "stretch";
        case Scaling::Default:
            break;
    }
    return "default";
}

const ResolvedOption* CliOptions::findResolved(const char* key) const {
    for (const ResolvedOption& option : resolved)
        if (option.key == key) return &option;
    return nullptr;
}

// ============================
// Parse
// ============================

CliOptions CliOptions::parse(int argc, char* argv[]) {
    CliOptions opts;
    const std::vector<std::string> args(argv, argv + argc);
    const cli_args::ScanResult scanned = cli_args::scan(args);

    // --debug decides which debug-only rows bind below, so it is set before any binding.
    lwe::debug::setEnabled(scanned.has("debug"));
    opts.debug = lwe::debug::enabled();

    // The config path is read before the rest of the parse runs, because
    // flag_config and the engine path lookup depend on the override.
    scanned.value("config", opts.info.config_path);
    if (!opts.info.config_path.empty()) {
        if (access(opts.info.config_path.c_str(), R_OK) != 0) {
            fprintf(stderr, "%s\n",
                    userMessage("Cannot read config '" + displayPath(opts.info.config_path) +
                                    "': the file is missing or not readable.",
                                "Pass a readable config.json to --config.", {}, "", {})
                        .c_str());
            exit(EXIT_FAILURE);
        }
        configPathOverride() = opts.info.config_path;
    }

    // Single resolve pass over the table: CLI > config > default, by key.
    // CLI flags override config.json, which overrides the defaults.
    const cli_args::CliGroupDef* groups = cli_args::cliGroups();
    for (size_t g = 0; g < static_cast<size_t>(cli_args::CliGroup::Count); ++g) {
        const cli_args::CliGroupDef& group = groups[g];
        for (const cli_args::CliOption* option = group.options; option->names[0]; ++option) {
            if (!option->key || !option->def) continue;
            ResolvedOption resolved;
            resolved.key = option->key;
            std::string cli_value;
            if (option->kind == cli_args::OptionKind::Flag) {
                if (scanned.has(option->key)) {
                    resolved.value = "true";
                    resolved.source = OptionSource::Cli;
                } else {
                    resolved.value = "false";
                    resolved.source = OptionSource::Default;
                }
            } else if (scanned.value(option->key, cli_value)) {
                resolved.value = cli_value;
                resolved.source = OptionSource::Cli;
            } else if (option->kind == cli_args::OptionKind::Int) {
                const std::string configured = flag_config::string(option->key);
                const int configured_int = flag_config::integer(option->key);
                if (!configured.empty()) {
                    resolved.value = configured;
                    resolved.source = OptionSource::Config;
                } else if (configured_int != 0) {
                    resolved.value = std::to_string(configured_int);
                    resolved.source = OptionSource::Config;
                } else {
                    resolved.value = option->def;
                }
            } else if (option->kind == cli_args::OptionKind::Real) {
                const std::string configured = flag_config::string(option->key);
                const float configured_real = flag_config::real(option->key);
                if (!configured.empty()) {
                    resolved.value = configured;
                    resolved.source = OptionSource::Config;
                } else if (configured_real != 0.0f) {
                    resolved.value = formatReal(configured_real);
                    resolved.source = OptionSource::Config;
                } else {
                    resolved.value = option->def;
                }
            } else {
                const std::string configured = flag_config::string(option->key);
                if (!configured.empty()) {
                    resolved.value = configured;
                    resolved.source = OptionSource::Config;
                } else if (std::string(option->key) == "resolution") {
                    // --effect-resolution and the effect_resolution key are older names for --resolution.
                    const std::string legacy = flag_config::string("effect_resolution");
                    if (!legacy.empty()) {
                        resolved.value = legacy;
                        resolved.source = OptionSource::Config;
                    } else {
                        resolved.value = option->def;
                    }
                } else if (std::string(option->key) == "log_level") {
                    resolved.value = DEBUG_BUILD ? "debug" : "info";
                } else {
                    resolved.value = option->def;
                }
            }
            opts.resolved.push_back(resolved);
        }
    }

    // Aliases are applied to the resolved records before binding, so there is
    // exactly one backend/log_level record, already holding the winning value.
    ResolvedOption* backend_record = nullptr;
    ResolvedOption* log_level_record = nullptr;
    for (ResolvedOption& option : opts.resolved) {
        if (option.key == "backend") backend_record = &option;
        if (option.key == "log_level") log_level_record = &option;
    }
    if (scanned.has("gnome")) {
        if (backend_record && backend_record->source == OptionSource::Cli) {
            fprintf(stderr, "warning: --gnome is ignored because --backend takes precedence\n");
        } else if (backend_record) {
            backend_record->value = "gnome";
            backend_record->source = OptionSource::Cli;
        }
    }
    // --quiet wins over --log-level and config.json.
    if (scanned.has("quiet") && log_level_record) {
        log_level_record->value = "error";
        log_level_record->source = OptionSource::Cli;
    }

    auto record = [&](const char* key) -> const ResolvedOption& {
        const ResolvedOption* found = opts.findResolved(key);
        static const ResolvedOption kMissing{"", "", OptionSource::Default};
        return found ? *found : kMissing;
    };
    auto text = [&](const char* key) { return record(key).value; };
    auto flag = [&](const char* key) { return scanned.has(key); };

    // ============================
    // Bind: diagnostics flags
    // ============================
    if (opts.debug) {
        opts.sandbox = flag("sandbox");
        opts.no_ui = flag("no_ui");
        {
            std::string value;
            if (scanned.value("disable_effects", value)) opts.diagnostics.disable_effects = value;
        }
        opts.diagnostics.disable_particles = flag("disable_particles");
        opts.diagnostics.disable_bloom = flag("disable_bloom");
    }

    // ============================
    // Bind: wallpaper
    // ============================
    if (!opts.sandbox && scanned.has("pkg")) {
        std::string value;
        scanned.value("pkg", value);
        opts.wallpaper.path = value;
        opts.wallpaper.pkg_flag = true;
    } else if (!opts.sandbox) {
        opts.wallpaper.path = scanned.positional;
    }
    opts.wallpaper.extract_only = flag("extract_only");
    opts.wallpaper.has_extract_dir = scanned.value("extract_dir", opts.wallpaper.extract_dir);
    opts.wallpaper.assets_dir = text("assets_dir");
    opts.wallpaper.list_properties = flag("list_properties");
    for (const std::string& entry : scanned.valuesFor("set_property")) {
        const size_t equals = entry.find('=');
        if (equals == std::string::npos) continue;
        opts.wallpaper.set_properties.emplace_back(entry.substr(0, equals), entry.substr(equals + 1));
    }

    // ============================
    // Bind: graphics
    // ============================
    opts.graphics.gpu = text("gpu");
    opts.graphics.list_gpus = flag("list_gpus");
    if (!resolution::parse(text("resolution"), opts.graphics.resolution)) {
        fprintf(stderr, "%s\n",
                invalidValueMessage("Unknown resolution '" + text("resolution") + "'; using auto.", "--resolution")
                    .c_str());
        opts.graphics.resolution = resolution::Setting{};
    }
    if (!antialias::parse(text("antialias"), opts.graphics.antialias)) {
        fprintf(
            stderr, "%s\n",
            invalidValueMessage("Unknown antialias '" + text("antialias") + "'; using off.", "--antialias").c_str());
        opts.graphics.antialias = antialias::Mode::Off;
    }
    if (!downscale::parse(text("downscale"), opts.graphics.downscale)) {
        fprintf(
            stderr, "%s\n",
            invalidValueMessage("Unknown downscale '" + text("downscale") + "'; using auto.", "--downscale").c_str());
        opts.graphics.downscale = downscale::Method::Auto;
    }
    {
        long value = 0;
        if (parseStrictInt(text("fps_limit"), value)) {
            opts.graphics.fps_limit = static_cast<int>(value);
        } else {
            fprintf(stderr, "%s\n",
                    invalidValueMessage("Invalid fps_limit '" + text("fps_limit") + "'; ignoring.", "--fps").c_str());
            opts.graphics.fps_limit = 0;
        }
    }
    parseScaling(text("scaling_mode"), opts.graphics.scaling);
    if (!parsePointerSource(text("pointer"), opts.graphics.pointer)) {
        fprintf(stderr, "%s\n",
                invalidValueMessage("Unknown --pointer '" + text("pointer") + "'; using auto.", "--pointer").c_str());
        opts.graphics.pointer = PointerSource::Auto;
    }
    opts.graphics.cover = flag("cover");
    opts.graphics.video_ram = flag("video_ram");
    opts.graphics.performance_profile = flag("performance_profile");
    opts.graphics.script_profile = flag("script_profile");
    opts.graphics.disable_mouse = flag("disable_mouse");
    opts.graphics.disable_parallax = flag("disable_parallax");
    opts.graphics.clamp = text("clamp");
    {
        float zoom = 0.0f;
        if (parseStrictReal(text("intro_zoom"), zoom) && zoom > 0.0f) {
            opts.graphics.intro_zoom = zoom;
        } else {
            fprintf(stderr, "%s\n",
                    invalidValueMessage("Invalid --intro-zoom '" + text("intro_zoom") + "'; using 1.0.", "--intro-zoom")
                        .c_str());
            opts.graphics.intro_zoom = 1.0f;
        }
        float duration = 0.0f;
        if (parseStrictReal(text("intro_duration"), duration) && duration > 0.0f) {
            opts.graphics.intro_duration = duration;
        } else {
            fprintf(stderr, "%s\n",
                    invalidValueMessage("Invalid --intro-duration '" + text("intro_duration") + "'; using 4.",
                                        "--intro-duration")
                        .c_str());
            opts.graphics.intro_duration = 4.0f;
        }
    }
    opts.parallax.smoothing = flag_config::real("parallax_smoothing");
    opts.parallax.scale = flag_config::real("parallax_scale");

    // ============================
    // Bind: display
    // ============================
    opts.display.screen_root = text("screen_root");
    {
        const std::string layer_text = text("layer");
        layer_options::Layer layer = layer_options::Layer::Background;
        if (layer_options::parseLayer(layer_text, layer)) {
            opts.display.layer = layer;
            opts.display.layer_set = record("layer").source != OptionSource::Default;
        } else {
            fprintf(stderr, "%s\n",
                    invalidValueMessage("Unknown layer '" + layer_text + "'; using background.", "--layer").c_str());
            opts.display.layer = layer_options::Layer::Background;
            opts.display.layer_set = false;
        }
    }
    if (!parseBackend(text("backend"), opts.display.backend)) {
        fprintf(stderr, "Invalid backend '%s' (expected: auto, layer-shell, gnome, window)\n",
                text("backend").c_str());
        exit(EXIT_FAILURE);
    }
    if (scanned.has("window")) {
        const std::string window_text = text("window");
        if (!parseWindowGeometry(window_text, opts.display.window))
            fprintf(stderr, "%s\n",
                    invalidValueMessage("Invalid --window '" + window_text + "'; ignoring.", "--window").c_str());
    }
    opts.display.list_outputs = flag("list_outputs");
    opts.display.install_gnome_support = flag("install_gnome_support");
    if (opts.debug) {
        opts.display.layer_size = text("layer_size");
        opts.display.layer_anchor = text("layer_anchor");
    }

    // ============================
    // Bind: transition
    // ============================
    opts.transition.effect = text("transition");
    opts.transition.mode = text("transition_mode");
    {
        long value = 0;
        if (parseStrictInt(text("transition_duration_ms"), value)) {
            opts.transition.duration_ms = static_cast<int>(value);
        } else {
            fprintf(
                stderr, "%s\n",
                invalidValueMessage("Invalid --transition-duration '" + text("transition_duration_ms") + "'; using 0.",
                                    "--transition-duration")
                    .c_str());
            opts.transition.duration_ms = 0;
        }
    }
    opts.transition.list_transitions = flag("list_transitions");

    // ============================
    // Bind: control
    // ============================
    opts.control.no_control = flag("no_control");
    opts.control.toggle_debug_ui = flag("toggle_debug_ui");
    opts.control.pause = flag("pause");
    opts.control.resume = flag("resume");
    opts.control.target_output = flag("screen_root") ? text("screen_root") : std::string();

    // ============================
    // Bind: audio
    // ============================
    opts.audio.silent = flag("silent");
    opts.audio.no_audio = opts.no_ui;
    opts.audio.no_audio_processing = flag("no_audio_processing");
    opts.audio.list_audio_devices = flag("list_audio_devices");
    opts.audio.audio_device = text("audio_device");
    {
        float value = 0.0f;
        if (parseStrictReal(text("volume"), value) && value >= 0.0f && value <= 100.0f) {
            opts.audio.volume = value;
            opts.audio.has_volume = record("volume").source != OptionSource::Default;
        } else {
            fprintf(stderr, "%s\n",
                    invalidValueMessage("Invalid --volume '" + text("volume") + "'; ignoring.", "--volume").c_str());
            opts.audio.volume = 100.0f;
            opts.audio.has_volume = false;
        }
    }

    // ============================
    // Bind: web
    // ============================
    // On by default (localhost only); --no-web-devtools opts out.
    opts.web.devtools = !flag("no_web_devtools");
    {
        long value = 0;
        if (parseStrictInt(text("web_devtools_port"), value) && value >= 1 && value <= 65535) {
            opts.web.devtools_port = static_cast<int>(value);
        } else {
            if (!parseStrictInt(text("web_devtools_port"), value))
                fprintf(
                    stderr, "%s\n",
                    invalidValueMessage("Invalid --web-devtools-port '" + text("web_devtools_port") + "'; using 9222.",
                                        "--web-devtools-port")
                        .c_str());
            opts.web.devtools_port = 9222;
        }
    }
    opts.web.devtools_browser = text("web_devtools_browser");
    if (!parseWebTransport(text("web_transport"), opts.web.transport)) {
        LOG_E("%s", invalidValueMessage("Invalid web_transport '" + text("web_transport") +
                                            "' (expected: auto, dma-buf, off-screen, snapshot).",
                                        "--web-transport")
                        .c_str());
        exit(EXIT_FAILURE);
    }

    // ============================
    // Bind: capture
    // ============================
    {
        capture::CaptureFlags flags;
        scanned.value("capture", flags.capture);
        scanned.value("capture_every", flags.every);
        scanned.value("capture_from", flags.from);
        scanned.value("capture_until", flags.until);
        scanned.value("capture_limit", flags.limit);
        scanned.value("capture_dir", flags.dir);
        scanned.value("capture_size", flags.size);
        scanned.value("capture_fps", flags.fps);
        scanned.value("screenshot", flags.screenshot);
        scanned.value("screenshot_delay", flags.screenshot_delay);
        flags.dump = opts.debug && flag("capture_dump");
        opts.capture = capture::parseCaptureOptions(flags);
    }
    if (opts.capture.enabled) forceCaptureHeadless(opts);
    if (opts.debug) opts.diagnostics.enabled = opts.capture.dump;

    // ============================
    // Bind: particles
    // ============================
    opts.particles.debug_bounds = scanned.hasSpelling("particle_debug", "--particle-debug-bounds") ||
                                  scanned.hasSpelling("particle_debug", "--particle-debug");
    opts.particles.debug_velocity = flag("particle_debug_velocity") ||
                                    scanned.hasSpelling("particle_debug", "--particle-debug");
    if (scanned.has("particle_debug_velocity_scale")) {
        float value = 0.0f;
        if (parseStrictReal(text("particle_debug_velocity_scale"), value)) {
            opts.particles.debug_velocity_scale = value;
        } else {
            fprintf(stderr, "%s\n",
                    invalidValueMessage("Invalid --particle-debug-velocity-scale '" +
                                            text("particle_debug_velocity_scale") + "'; using 0.",
                                        "--particle-debug-velocity-scale")
                        .c_str());
            opts.particles.debug_velocity_scale = 0.0f;
        }
    }
    if (scanned.has("particle_debug_max_particles")) {
        long value = 0;
        if (parseStrictInt(text("particle_debug_max_particles"), value)) {
            opts.particles.max_particles = static_cast<int>(value);
        } else {
            fprintf(stderr, "%s\n",
                    invalidValueMessage("Invalid --particle-debug-max-particles '" +
                                            text("particle_debug_max_particles") + "'; using 0.",
                                        "--particle-debug-max-particles")
                        .c_str());
            opts.particles.max_particles = 0;
        }
    }

    // ============================
    // Bind: info
    // ============================
    opts.info.help = cli_args::hasFlag(args, {"-h", "--help"});
    opts.info.version = flag("version");
    opts.info.help_json = flag("help_json");
    {
        const log_level_t fallback_level = DEBUG_BUILD ? LOG_LEVEL_DEBUG : LOG_LEVEL_INFO;
        if (!parseLogLevel(text("log_level"), opts.info.log_level)) {
            fprintf(stderr, "%s\n",
                    invalidValueMessage("Unknown log level '" + text("log_level") + "'; using default.", "--log-level")
                        .c_str());
            opts.info.log_level = fallback_level;
        }
    }

    return opts;
}

void CliOptions::logResolvedOptions() const {
    const std::string config_path = flag_config::loadedPath();
    LOG_TAG_D("OPTIONS", "Config: %s; precedence: CLI > config > default",
              config_path.empty() ? "<none>" : config_path.c_str());
    for (const ResolvedOption& option : resolved)
        LOG_TAG_D("OPTIONS", "%s=%s (%s)", option.key.c_str(),
                  option.value.empty() ? "<unset>" : option.value.c_str(), sourceName(option.source));
    const char* effective_scaling = graphics.cover || graphics.scaling == Scaling::Default ||
                                            graphics.scaling == Scaling::Fill
                                        ? "cover"
                                        : (graphics.scaling == Scaling::Stretch ? "stretch" : "fit");
    LOG_TAG_D("OPTIONS", "Effective scaling: %s%s", effective_scaling,
              graphics.cover ? " (--cover override)" : "");
}
