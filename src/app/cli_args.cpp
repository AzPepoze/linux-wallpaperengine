#include "app/cli_args.h"

#include <string.h>

#include <algorithm>
#include <string>

#include "shared/core/debug_mode.h"
#include "wallpaper/transition/transition_catalog.h"

namespace cli_args {
namespace {

constexpr CliOption kSentinel = {{nullptr}, nullptr};

// ============================
// Option table
// ============================
// Row shape: names, value placeholder, build, description, ignored, key,
// kind, default text, choices. key/def drive the resolve pass in
// cli_options; def == nullptr keeps a bound row out of the records.

constexpr CliOption kWallpaper[] = {
    {{"<wallpaper>", nullptr}, nullptr, CliBuild::All, "Wallpaper project directory, .pkg file or video file"},
    {{"--pkg", nullptr}, "<path>", CliBuild::All, "Treat the given path as a package", false, "pkg", OptionKind::String, ""},
    {{"--extract-only", nullptr}, nullptr, CliBuild::All, "Extract the package and exit", false, "extract_only", OptionKind::Flag, ""},
    {{"--extract-dir", nullptr}, "<path>", CliBuild::All, "Target directory for extraction", false, "extract_dir", OptionKind::String, ""},
    {{"--assets-dir", nullptr}, "<path>", CliBuild::All, "Wallpaper Engine install root or its assets/ directory", false, "assets_dir", OptionKind::String, ""},
    {{"--set-property", nullptr}, "<name=value>", CliBuild::All, "Override a project property (repeatable)", false, "set_property", OptionKind::Repeat, nullptr},
    {{"--list-properties", "-l", nullptr}, nullptr, CliBuild::All, "List the wallpaper's user properties and exit", false, "list_properties", OptionKind::Flag, ""},
    kSentinel,
};

constexpr CliOption kGraphics[] = {
    {{"--performance-profile", nullptr}, nullptr, CliBuild::All, "Log presented FPS and frame intervals every 10 s", false, "performance_profile", OptionKind::Flag, ""},
    {{"--intro-zoom", nullptr}, "<factor>", CliBuild::All, "Startup zoom factor (default 1.0)", false, "intro_zoom", OptionKind::Real, "1.0"},
    {{"--intro-duration", nullptr}, "<seconds>", CliBuild::All, "Startup zoom duration (default 4)", false, "intro_duration", OptionKind::Real, "4"},
    {{"--resolution", "--effect-resolution", nullptr},
     "<auto|native|WxH>",
     CliBuild::All,
     "Layer render size: auto follows the output, native the authored size, WxH a fixed reference output",
     false,
     "resolution",
     OptionKind::String,
     "auto",
     nullptr,
     nullptr,
     true},
    {{"--antialias", nullptr},
     "<off|fxaa|smaa|msaa2|msaa4|msaa8>",
     CliBuild::All,
     "Edge smoothing: fxaa and smaa are post filters; msaa2/4/8 multisample the scene",
     false,
     "antialias",
     OptionKind::Enum,
     "off",
     "off|fxaa|smaa|msaa2|msaa4|msaa8",
     nullptr,
     true},
    {{"--downscale", nullptr},
     "<off|auto|mipmap|aniso|box|lanczos>",
     CliBuild::All,
     "Texture size: auto and mipmap/aniso use mip levels, box and lanczos shrink to the output on load and on resize",
     false,
     "downscale",
     OptionKind::Enum,
     "auto",
     "off|auto|mipmap|aniso|box|lanczos",
     nullptr,
     true},
    {{"--gpu", nullptr}, "<id>", CliBuild::All, "Select a GPU by index or name", false, "gpu", OptionKind::String, "", nullptr, nullptr, true},
    {{"--list-gpus", nullptr}, nullptr, CliBuild::All, "List available GPUs and exit", false, "list_gpus", OptionKind::Flag, ""},
    {{"-f", "--fps", nullptr}, "<n>", CliBuild::All, "Frame-rate cap; 0 or omitted follows the display", false, "fps_limit", OptionKind::Int, "0", nullptr, nullptr, true, true},
    {{"--scaling", nullptr}, "<default|fit|fill|stretch>", CliBuild::All, "fill crops to cover, fit letterboxes", false, "scaling_mode", OptionKind::Enum, "", "default|fit|fill|stretch", nullptr, true, true},
    {{"--pointer", nullptr}, "<auto|x11|hyprland|surface|evdev>", CliBuild::All, "Where the mouse position comes from", false, "pointer", OptionKind::Enum, "auto", "auto|x11|hyprland|surface|evdev", nullptr, true},
    {{"--disable-mouse", nullptr}, nullptr, CliBuild::All, "Ignore the mouse; the wallpaper never reacts to it", false, "disable_mouse", OptionKind::Flag, "", nullptr, nullptr, true, true},
    {{"--disable-parallax", nullptr}, nullptr, CliBuild::All, "Turn off camera parallax", false, "disable_parallax", OptionKind::Flag, "", nullptr, nullptr, true, true},
    {{"--clamp", "--clamping", nullptr}, "<mode>", CliBuild::All, "Accepted and ignored", false, "clamp", OptionKind::String, ""},
    {{"--cover", nullptr}, nullptr, CliBuild::All, "Force cover scaling, ignoring the project's fit", false, "cover", OptionKind::Flag, "", nullptr, nullptr, true},
    {{"--video-ram", nullptr}, nullptr, CliBuild::All, "Load video files fully into RAM instead of streaming", false, "video_ram", OptionKind::Flag, "", nullptr, nullptr, true},
    {{"--script-profile", nullptr}, nullptr, CliBuild::All, "Log the most expensive scripts every ~10 s", false, "script_profile", OptionKind::Flag, ""},
    kSentinel,
};

constexpr CliOption kDisplay[] = {
    {{"-r", "--screen-root", nullptr}, "<output>", CliBuild::All, "Draw as a layer-shell surface on the named output", false, "screen_root", OptionKind::String, ""},
    {{"--layer", nullptr}, "<background|bottom|top|overlay>", CliBuild::All, "Layer-shell layer (default background)", false, "layer", OptionKind::Enum, "background", "background|bottom|top|overlay", nullptr, true},
    {{"--backend", nullptr}, "<auto|layer-shell|gnome|window>", CliBuild::All, "Desktop backend (default auto)", false, "backend", OptionKind::Enum, "auto", "auto|layer-shell|gnome|window"},
    {{"--gnome", nullptr}, nullptr, CliBuild::All, "Use the GNOME extension window backend (same as --backend gnome)", false, "gnome", OptionKind::Flag, ""},
    {{"--install-gnome-support", nullptr}, nullptr, CliBuild::All, "Install or update the GNOME Shell extension, even when GNOME is not detected, and exit", false, "install_gnome_support", OptionKind::Flag, ""},
    {{"--layer-size", nullptr}, "<WxH>", CliBuild::Debug, "Use a small anchored rectangle (for example 320x180)", false, "layer_size", OptionKind::String, ""},
    {{"--layer-anchor", nullptr}, "<edges>", CliBuild::Debug, "Anchor edges for --layer-size (for example top-left)", false, "layer_anchor", OptionKind::String, ""},
    {{"--window", nullptr}, "<XxYxWxH>", CliBuild::All, "Windowed mode at this size; the X,Y position is not applied", false, "window", OptionKind::String, ""},
    {{"--list-outputs", nullptr}, nullptr, CliBuild::All, "List output names for -r and exit", false, "list_outputs", OptionKind::Flag, ""},
    kSentinel,
};

// The transition choices come from the catalog: none and random, then every effect name in index order.
std::string transitionChoices() {
    std::string choices = "none|random";
    for (int index = 0; index < lwe::transition::effectCount(); ++index) {
        const lwe::transition::EffectInfo* effect = lwe::transition::effectByIndex(index);
        if (effect) choices += std::string("|") + effect->name;
    }
    return choices;
}

constexpr CliOption kTransition[] = {
    {{"--transition", nullptr}, "<name|none|random>", CliBuild::All, "Transition shader (default fade; 0-26 accepted)", false, "transition", OptionKind::Enum, "", nullptr, transitionChoices, true, true},
    {{"--transition-duration", nullptr}, "<ms>", CliBuild::All, "Transition length in milliseconds (default 1000)", false, "transition_duration_ms", OptionKind::Int, "1000", nullptr, nullptr, true, true},
    {{"--transition-mode", nullptr}, "<freeze|continue>", CliBuild::All, "Outgoing wallpaper behavior during the fade", false, "transition_mode", OptionKind::Enum, "freeze", "freeze|continue", nullptr, true, true},
    {{"--list-transitions", nullptr}, nullptr, CliBuild::All, "List transition names and exit", false, "list_transitions", OptionKind::Flag, ""},
    kSentinel,
};

constexpr CliOption kControl[] = {
    {{"--no-control", nullptr}, nullptr, CliBuild::All, "Do not hand off to or own a control socket", false, "no_control", OptionKind::Flag, ""},
    {{"--toggle-debug-ui", nullptr}, nullptr, CliBuild::Debug, "Show or hide the debug panel of the running wallpaper on this output", false, "toggle_debug_ui", OptionKind::Flag, "", nullptr, nullptr, false, false, true},
    {{"--pause", nullptr}, nullptr, CliBuild::All, "Pause every running wallpaper, or only the one on -r <output>", false, "pause", OptionKind::Flag, nullptr},
    {{"--resume", nullptr}, nullptr, CliBuild::All, "Continue paused wallpapers", false, "resume", OptionKind::Flag, nullptr},
    kSentinel,
};

constexpr CliOption kAudio[] = {
    {{"-s", "--silent", "--mute", "--no-audio"}, nullptr, CliBuild::All, "Mute output; the visualizer keeps working", false, "silent", OptionKind::Flag, "", nullptr, nullptr, true, true},
    {{"--volume", nullptr}, "<n>", CliBuild::All, "Master volume percent (0-100)", false, "volume", OptionKind::Real, "100", nullptr, nullptr, true, true},
    {{"--audio-device", nullptr},
     "<name>",
     CliBuild::All,
     "Output device, name or part of it; 'default' = system output",
     false,
     "audio_device",
     OptionKind::String,
     "",
     nullptr,
     nullptr,
     true,
     true},
    {{"--no-audio-processing", nullptr}, nullptr, CliBuild::All, "Skip the spectrum capture; visualizer stays at zero", false, "no_audio_processing", OptionKind::Flag, "", nullptr, nullptr, true, true},
    {{"--list-audio-devices", nullptr}, nullptr, CliBuild::All, "List output devices and exit", false, "list_audio_devices", OptionKind::Flag, ""},
    kSentinel,
};

constexpr CliOption kWeb[] = {
    {{"--no-web-devtools", nullptr}, nullptr, CliBuild::All, "Disable the localhost remote-debug server", false, "no_web_devtools", OptionKind::Flag, "", nullptr, nullptr, true},
    {{"--web-devtools-port", nullptr}, "<port>", CliBuild::All, "DevTools port (default 9222)", false, "web_devtools_port", OptionKind::Int, "9222"},
    {{"--web-devtools-browser", nullptr}, "<cmd>", CliBuild::All, "Browser command for DevTools (default xdg-open)", false, "web_devtools_browser", OptionKind::String, ""},
    {{"--web-transport", nullptr}, "<auto|dma-buf|off-screen|snapshot>", CliBuild::All, "Transport (default auto)", false, "web_transport", OptionKind::Enum, "auto", "auto|dma-buf|off-screen|snapshot", nullptr, true},
    kSentinel,
};

constexpr CliOption kDiagnostics[] = {
    {{"--debug", nullptr}, nullptr, CliBuild::All, "Turn on the debug panel and debug options", false, "debug", OptionKind::Flag, ""},
    {{"--sandbox", nullptr}, nullptr, CliBuild::Debug, "Run the debug effect sandbox", false, "sandbox", OptionKind::Flag, "", nullptr, nullptr, false, false, true},
    {{"--no-ui", nullptr}, nullptr, CliBuild::Debug, "Start without the ImGui UI", false, "no_ui", OptionKind::Flag, ""},
    {{"--disable-effects", nullptr}, "<pattern>", CliBuild::Debug, "Disable effects matching substring (*/all = all)", false, "disable_effects", OptionKind::String, ""},
    {{"--disable-particles", nullptr}, nullptr, CliBuild::Debug, "Disable particles in diagnostics", false, "disable_particles", OptionKind::Flag, ""},
    {{"--disable-bloom", nullptr}, nullptr, CliBuild::Debug, "Disable bloom in diagnostics", false, "disable_bloom", OptionKind::Flag, ""},
    kSentinel,
};

constexpr CliOption kCapture[] = {
    {{"--capture", nullptr}, "<times>", CliBuild::All, "Shots at these scene seconds, e.g. 0.2,1,3", false, "capture", OptionKind::String, nullptr},
    {{"--capture-every", nullptr}, "<s|frame>", CliBuild::All, "Repeating shots every s seconds, or every frame", false, "capture_every", OptionKind::String, nullptr},
    {{"--capture-from", nullptr}, "<s>", CliBuild::All, "Start of the repeat (default 0)", false, "capture_from", OptionKind::String, nullptr},
    {{"--capture-until", nullptr}, "<s>", CliBuild::All, "Stop the repeat at this scene time", false, "capture_until", OptionKind::String, nullptr},
    {{"--capture-limit", nullptr}, "<n>", CliBuild::All, "Max shots (default 100); the run exits when reached", false, "capture_limit", OptionKind::String, nullptr},
    {{"--capture-dir", nullptr}, "<dir>", CliBuild::All, "Output folder (default ./captures/<wallpaper>)", false, "capture_dir", OptionKind::String, nullptr},
    {{"--capture-size", nullptr}, "<WxH>", CliBuild::All, "Output size (default 1920x1080)", false, "capture_size", OptionKind::String, nullptr},
    {{"--capture-fps", nullptr}, "<n>", CliBuild::All, "Fixed time step (default 60)", false, "capture_fps", OptionKind::String, nullptr},
    {{"--capture-dump", nullptr}, nullptr, CliBuild::Debug, "Diagnostics folder per shot (render graph, shaders, uniforms)", false, "capture_dump", OptionKind::Flag, nullptr},
    {{"--screenshot", nullptr}, "<path>", CliBuild::All, "One shot written to this exact path", false, "screenshot", OptionKind::String, nullptr},
    {{"--screenshot-delay", nullptr}, "<s>", CliBuild::All, "Scene time of the --screenshot shot (default 0)", false, "screenshot_delay", OptionKind::String, nullptr},
    kSentinel,
};

constexpr CliOption kParticles[] = {
    {{"--particle-debug", "--particle-debug-bounds", nullptr}, nullptr, CliBuild::All, "Draw particle bounds", false, "particle_debug", OptionKind::Flag, ""},
    {{"--particle-debug-velocity", nullptr}, nullptr, CliBuild::All, "Draw particle velocity vectors", false, "particle_debug_velocity", OptionKind::Flag, ""},
    {{"--particle-debug-velocity-scale", nullptr}, "<f>", CliBuild::All, "Velocity vector scale", false, "particle_debug_velocity_scale", OptionKind::Real, "0"},
    {{"--particle-debug-max-particles", nullptr}, "<n>", CliBuild::All, "Cap the number of particles drawn", false, "particle_debug_max_particles", OptionKind::Int, "0"},
    kSentinel,
};

constexpr CliOption kInfo[] = {
    {{"--version", "-V", nullptr}, nullptr, CliBuild::All, "Print the version and exit", false, "version", OptionKind::Flag, ""},
    {{"--help-json", nullptr}, nullptr, CliBuild::All, "Print every option as JSON and exit", false, "help_json", OptionKind::Flag, ""},
    {{"--config", nullptr}, "<path>", CliBuild::All, "Read this config.json instead of searching for one", false, "config", OptionKind::String, nullptr},
    {{"--log-level", nullptr}, "<debug|info|warn|error>", CliBuild::All, "Lowest log level to print", false, "log_level", OptionKind::Enum, "info", "debug|info|warn|error"},
    {{"--quiet", "-q", nullptr}, nullptr, CliBuild::All, "Print only errors; same as --log-level error", false, "quiet", OptionKind::Flag, ""},
    kSentinel,
};

// Launcher flags are consumed so they never become the positional wallpaper.
constexpr CliOption kCompatibility[] = {
    {{"--noautomute", nullptr}, nullptr, CliBuild::All, "Accepted for launcher compatibility; ignored", true},
    {{"--no-fullscreen-pause", nullptr}, nullptr, CliBuild::All, "Accepted for launcher compatibility; ignored", true},
    {{"--fullscreen-pause-only-active", nullptr},
     nullptr,
     CliBuild::All,
     "Accepted for launcher compatibility; ignored",
     true},
    {{"--fullscreen-pause-ignore-appid", nullptr},
     "<id>",
     CliBuild::All,
     "Accepted for launcher compatibility; ignored",
     true},
    {{"--screen-span", nullptr}, "<names>", CliBuild::All, "Accepted for launcher compatibility; ignored", true},
    {{"--bg", nullptr}, "<id/path>", CliBuild::All, "Accepted for launcher compatibility; ignored", true},
    {{"--dump-structure", nullptr}, nullptr, CliBuild::All, "Accepted for launcher compatibility; ignored", true},
    kSentinel,
};

constexpr CliGroupDef kGroups[] = {
    {CliGroup::Wallpaper, "Wallpaper", kWallpaper},
    {CliGroup::Graphics, "Graphics", kGraphics},
    {CliGroup::Display, "Display", kDisplay},
    {CliGroup::Transition, "Transition", kTransition},
    {CliGroup::Control, "Control", kControl},
    {CliGroup::Audio, "Audio", kAudio},
    {CliGroup::Web, "Web", kWeb},
    {CliGroup::Diagnostics, "Diagnostics", kDiagnostics},
    {CliGroup::Capture, "Capture", kCapture},
    {CliGroup::Particles, "Particles", kParticles},
    {CliGroup::Info, "Info", kInfo},
    {CliGroup::Compatibility, "Compatibility", kCompatibility},
};
static_assert(sizeof(kGroups) / sizeof(kGroups[0]) == static_cast<size_t>(CliGroup::Count),
              "cli group table out of sync with CliGroup");

// ============================
// Helpers
// ============================

size_t rowWidth(const CliOption& option) {
    size_t width = strlen(option.names[0]);
    for (int i = 1; option.names[i]; ++i) width += 2 + strlen(option.names[i]);
    if (option.value) width += 1 + strlen(option.value);
    return width;
}

void printRow(FILE* out, const CliOption& option, size_t width) {
    std::string names = option.names[0];
    for (int i = 1; option.names[i]; ++i) names += std::string(", ") + option.names[i];
    if (option.value) names += std::string(" ") + option.value;
    fprintf(out, "  %-*s  %s\n", static_cast<int>(width), names.c_str(), option.description);
}

const CliOption* findOption(const std::string& arg, std::string* matched_name, std::string* inline_value) {
    for (const CliGroupDef& def : kGroups)
        for (const CliOption* option = def.options; option->names[0]; ++option)
            for (int i = 0; option->names[i]; ++i) {
                const std::string name = option->names[i];
                if (arg == name) {
                    if (matched_name) *matched_name = name;
                    if (inline_value) inline_value->clear();
                    return option;
                }
                if (arg.rfind(name + "=", 0) == 0) {
                    if (matched_name) *matched_name = name;
                    if (inline_value) *inline_value = arg.substr(name.size() + 1);
                    return option;
                }
            }
    return nullptr;
}

}  // namespace

const CliGroupDef* cliGroups() {
    return kGroups;
}

bool visible(const CliOption& option) {
    return option.build != CliBuild::Debug || lwe::debug::enabled();
}

bool takesValue(const std::string& arg) {
    for (const CliGroupDef& def : kGroups)
        for (const CliOption* option = def.options; option->names[0]; ++option)
            for (int i = 0; option->names[i]; ++i)
                if (arg == option->names[i]) return option->value != nullptr;
    return false;
}

std::vector<std::string> detectedFor(const DetectedChoices& detected, const CliOption& option) {
    if (!option.key) return {};
    const auto found = detected.find(option.key);
    return found == detected.end() ? std::vector<std::string>{} : found->second;
}

// ============================
// Help
// ============================

void printHelp(FILE* out, const DetectedChoices& detected) {
    size_t width = 0;
    for (const CliGroupDef& def : kGroups)
        for (const CliOption* option = def.options; option->names[0]; ++option)
            if (visible(*option)) width = std::max(width, rowWidth(*option));

    fprintf(out, "Usage: linux-wallpaperengine [options] <wallpaper>\n");
    for (const CliGroupDef& def : kGroups) {
        bool any_visible = false;
        for (const CliOption* option = def.options; option->names[0]; ++option) {
            if (!visible(*option)) continue;
            any_visible = true;
            break;
        }
        if (!any_visible) continue;
        fprintf(out, "\n%s:\n", def.title);
        for (const CliOption* option = def.options; option->names[0]; ++option) {
            if (!visible(*option)) continue;
            printRow(out, *option, width);
            for (const std::string& value : detectedFor(detected, *option))
                fprintf(out, "  %-*s    %s\n", static_cast<int>(width), "", value.c_str());
        }
    }
}

// ============================
// Scan
// ============================

bool ScanResult::has(const char* key) const {
    return spellings.find(key) != spellings.end();
}

bool ScanResult::value(const char* key, std::string& out) const {
    const auto it = values.find(key);
    if (it == values.end()) return false;
    out = it->second;
    return true;
}

std::vector<std::string> ScanResult::valuesFor(const char* key) const {
    const auto it = repeats.find(key);
    return it == repeats.end() ? std::vector<std::string>{} : it->second;
}

bool ScanResult::hasSpelling(const char* key, const char* spelling) const {
    const auto it = spellings.find(key);
    if (it == spellings.end()) return false;
    return std::find(it->second.begin(), it->second.end(), spelling) != it->second.end();
}

std::vector<DebugOnlyUse> debugOnlyUses(const std::vector<std::string>& args) {
    std::vector<DebugOnlyUse> uses;
    if (lwe::debug::enabled()) return uses;
    const ScanResult scanned = scan(args);
    for (const CliGroupDef& def : kGroups)
        for (const CliOption* option = def.options; option->names[0]; ++option) {
            if (option->build != CliBuild::Debug || !option->key || !scanned.has(option->key)) continue;
            uses.push_back(DebugOnlyUse{scanned.spellings.at(option->key).front(), option->stops_without_debug});
        }
    return uses;
}

ScanResult scan(const std::vector<std::string>& args) {
    ScanResult result;
    bool have_positional = false;
    for (size_t i = 1; i < args.size(); ++i) {
        const std::string& arg = args[i];
        if (arg.empty()) continue;

        std::string matched;
        std::string inline_value;
        const CliOption* option = arg[0] == '-' ? findOption(arg, &matched, &inline_value) : nullptr;
        const bool has_inline = !matched.empty() && arg == matched + "=" + inline_value;

        if (option) {
            if (option->key) result.spellings[option->key].push_back(matched);
            if (option->ignored) {
                result.unknown.push_back(arg);
                // Consume an ignored option's value so it is not taken as the wallpaper.
                if (option->value && !has_inline && i + 1 < args.size()) ++i;
                continue;
            }
            if (option->value) {
                std::string value;
                bool have_value = false;
                if (has_inline) {
                    value = inline_value;
                    have_value = true;
                } else if (i + 1 < args.size()) {
                    value = args[++i];
                    have_value = true;
                }
                if (have_value && option->key) {
                    if (option->kind == OptionKind::Repeat) {
                        result.repeats[option->key].push_back(value);
                        result.values[option->key] = value;
                    } else {
                        result.values[option->key] = value;
                    }
                }
            }
            continue;
        }

        if (arg[0] == '-') {
            result.unknown.push_back(arg);
            continue;
        }
        if (!have_positional && arg.find('=') == std::string::npos) {
            result.positional = arg;
            have_positional = true;
        }
    }
    return result;
}

// ============================
// Legacy accessors
// ============================
// Kept for callers that query by spelling; optionValue/optionValues/hasFlag
// accept names that are not table rows, so they stay direct token scans.

bool optionValue(const std::vector<std::string>& args, const std::vector<std::string>& names, std::string& out) {
    bool found = false;
    for (size_t i = 1; i < args.size(); ++i) {
        for (const std::string& name : names) {
            if (args[i] == name && i + 1 < args.size()) {
                out = args[i + 1];
                found = true;
            } else if (args[i].rfind(name + "=", 0) == 0) {
                out = args[i].substr(name.size() + 1);
                found = true;
            }
        }
    }
    return found;
}

std::vector<std::string> optionValues(const std::vector<std::string>& args, const std::vector<std::string>& names) {
    std::vector<std::string> values;
    for (size_t i = 1; i < args.size(); ++i) {
        for (const std::string& name : names) {
            if (args[i] == name && i + 1 < args.size()) {
                values.push_back(args[i + 1]);
                ++i;
                break;
            }
            if (args[i].rfind(name + "=", 0) == 0) {
                values.push_back(args[i].substr(name.size() + 1));
                break;
            }
        }
    }
    return values;
}

bool hasFlag(const std::vector<std::string>& args, const std::vector<std::string>& names) {
    for (size_t i = 1; i < args.size(); ++i)
        if (std::find(names.begin(), names.end(), args[i]) != names.end()) return true;
    return false;
}

std::string positional(const std::vector<std::string>& args) {
    return scan(args).positional;
}

std::vector<std::string> unknownOptions(const std::vector<std::string>& args) {
    return scan(args).unknown;
}

}  // namespace cli_args
