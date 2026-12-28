#include "app/cli_options.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>

#include "shared/core/build_config.h"
#include "shared/core/config_candidates.h"
#include "shared/core/debug_mode.h"
#include "test_util.h"

namespace {
CliOptions parse(const std::vector<std::string>& args) {
    std::vector<char*> argv;
    argv.reserve(args.size());
    for (const std::string& arg : args) argv.push_back(const_cast<char*>(arg.c_str()));
    return CliOptions::parse(static_cast<int>(argv.size()), argv.data());
}
const ResolvedOption* findResolved(const CliOptions& opts, const char* key) {
    return opts.findResolved(key);
}

int countResolved(const CliOptions& opts, const char* key) {
    int count = 0;
    for (const ResolvedOption& option : opts.resolved)
        if (option.key == key) ++count;
    return count;
}
}  // namespace

int main() {
    char dir[] = "/tmp/lwe-cli-options-XXXXXX";
    CHECK(mkdtemp(dir) != nullptr);
    CHECK(chdir(dir) == 0);

    FILE* config = fopen("config.json", "w");
    CHECK(config != nullptr);
    fputs(
        "{\"scaling_mode\":\"fill\",\"parallax_smoothing\":0.25,\"parallax_scale\":40.0,"
        "\"transition\":\"crt\",\"web_transport\":\"snapshot\",\"effect_resolution\":\"native\","
        "\"screen_root\":\"DP-9\",\"fps_limit\":60,\"volume\":40,\"layer\":\"bottom\","
        "\"pause\":true,\"resume\":true}",
        config);
    fclose(config);

    // Runtime commands come from the command line only; config.json never triggers them or sets their output.
    {
        const CliOptions opts = parse({"app", "/wp"});
        CHECK(!opts.control.pause && !opts.control.resume);
        CHECK(opts.control.target_output.empty());
        CHECK(opts.display.screen_root == "DP-9");
    }
    {
        const CliOptions opts = parse({"app", "--pause", "-r", "DP-2"});
        CHECK(opts.control.pause && !opts.control.resume);
        CHECK(opts.control.target_output == "DP-2");
    }
    {
        const CliOptions opts = parse({"app", "--resume"});
        CHECK(!opts.control.pause && opts.control.resume);
        CHECK(opts.control.target_output.empty());
    }

    // config.json fills in when the CLI flag is absent.
    {
        const CliOptions opts = parse({"app", "/wp"});
        CHECK(opts.graphics.scaling == Scaling::Fill);
        CHECK(opts.graphics.resolution.mode == resolution::Setting::Mode::Native);
        const ResolvedOption* scaling = findResolved(opts, "scaling_mode");
        CHECK(scaling && scaling->value == "fill" && scaling->source == OptionSource::Config);
        const ResolvedOption* fps = findResolved(opts, "fps_limit");
        CHECK(fps && fps->value == "60" && fps->source == OptionSource::Config);
        CHECK(opts.display.screen_root == "DP-9");
        CHECK(opts.display.layer == layer_options::Layer::Bottom && opts.display.layer_set);
        CHECK(opts.graphics.fps_limit == 60);
        CHECK(opts.audio.has_volume && opts.audio.volume == 40.0f);
        const ResolvedOption* volume = findResolved(opts, "volume");
        CHECK(volume && volume->value == "40" && volume->source == OptionSource::Config);
        CHECK(opts.parallax.smoothing == 0.25f);
        CHECK(opts.parallax.scale == 40.0f);
        CHECK(opts.transition.effect == "crt");
        CHECK(opts.web.transport == WebTransport::Snapshot);
    }

    // A CLI flag overrides the config.
    {
        const CliOptions opts = parse({"app", "--scaling", "fit", "--web-transport", "dma-buf", "/wp"});
        CHECK(opts.graphics.scaling == Scaling::Fit);
        const ResolvedOption* scaling = findResolved(opts, "scaling_mode");
        CHECK(scaling && scaling->value == "fit" && scaling->source == OptionSource::Cli);
        CHECK(opts.web.transport == WebTransport::DmaBuf);
    }

    // CLI values in --name=value form override the config, including the new config keys.
    {
        const CliOptions opts = parse({"app", "--scaling=stretch", "--fps=30", "--volume", "55.5", "-r", "DP-2", "--layer", "top", "/wp"});
        CHECK(opts.graphics.scaling == Scaling::Stretch);
        CHECK(opts.graphics.fps_limit == 30);
        CHECK(opts.audio.has_volume && opts.audio.volume == 55.5f);
        CHECK(opts.display.screen_root == "DP-2");
        CHECK(opts.display.layer == layer_options::Layer::Top && opts.display.layer_set);
        const ResolvedOption* fps = findResolved(opts, "fps_limit");
        CHECK(fps && fps->value == "30" && fps->source == OptionSource::Cli);
    }

    // An out-of-range volume and a non-numeric fps are ignored, not applied.
    {
        const CliOptions opts = parse({"app", "--volume", "101", "--fps", "fast", "/wp"});
        CHECK(!opts.audio.has_volume);
        CHECK(opts.graphics.fps_limit == 0);
    }

    // --gnome loses to an explicit --backend, and there is still one backend record.
    {
        const CliOptions opts = parse({"app", "--gnome", "--backend", "window", "/wp"});
        CHECK(countResolved(opts, "backend") == 1);
        const ResolvedOption* backend = findResolved(opts, "backend");
        CHECK(backend && backend->value == "window" && backend->source == OptionSource::Cli);
        CHECK(opts.display.backend == Backend::Window);
    }
    {
        const CliOptions opts = parse({"app", "--gnome", "/wp"});
        const ResolvedOption* backend = findResolved(opts, "backend");
        CHECK(backend && backend->value == "gnome" && backend->source == OptionSource::Cli);
    }

    // Typed pointer and layer fields; invalid values fall back at parse time.
    {
        const CliOptions opts = parse({"app", "--pointer", "hyprland", "/wp"});
        CHECK(opts.graphics.pointer == PointerSource::Hyprland);
        const CliOptions bad_pointer = parse({"app", "--pointer", "bogus", "/wp"});
        CHECK(bad_pointer.graphics.pointer == PointerSource::Auto);
        const CliOptions bad_layer = parse({"app", "--layer", "middle", "/wp"});
        CHECK(bad_layer.display.layer == layer_options::Layer::Background);
        CHECK(!bad_layer.display.layer_set);
        const CliOptions gnome = parse({"app", "--gnome", "/wp"});
        CHECK(gnome.display.backend == Backend::Gnome);
    }

    {
        const CliOptions opts = parse({"app", "--resolution", "native", "/wp"});
        CHECK(opts.graphics.resolution.mode == resolution::Setting::Mode::Native);
        CHECK(opts.wallpaper.path == "/wp");
    }

    {
        const CliOptions opts = parse({"app", "--resolution", "auto", "--performance-profile", "/wp"});
        CHECK(opts.graphics.resolution.mode == resolution::Setting::Mode::Auto);
        CHECK(opts.graphics.performance_profile);
        CHECK(opts.wallpaper.path == "/wp");
    }

    // The older --effect-resolution spelling still works.
    {
        const CliOptions opts = parse({"app", "--effect-resolution", "native", "/wp"});
        CHECK(opts.graphics.resolution.mode == resolution::Setting::Mode::Native);
        CHECK(opts.wallpaper.path == "/wp");
    }

    {
        const CliOptions opts = parse({"app", "--resolution", "3840x2160", "/wp"});
        CHECK(opts.graphics.resolution.mode == resolution::Setting::Mode::Fixed);
        CHECK(opts.graphics.resolution.width == 3840);
        CHECK(opts.graphics.resolution.height == 2160);
    }

    // An unknown value falls back to auto.
    {
        const CliOptions opts = parse({"app", "--resolution", "bogus", "/wp"});
        CHECK(opts.graphics.resolution.mode == resolution::Setting::Mode::Auto);
    }

    {
        const CliOptions opts = parse({"app", "--window", "-100x20x1280x720", "/wp"});
        CHECK(opts.display.window.set);
        CHECK(opts.display.window.x == -100);
        CHECK(opts.display.window.y == 20);
        CHECK(opts.display.window.width == 1280);
        CHECK(opts.display.window.height == 720);
        CHECK(opts.wallpaper.path == "/wp");
    }

    // Upstream names that are accepted but do nothing; their values never become the wallpaper path.
    {
        const CliOptions opts = parse({"app", "--bg", "123", "/wp"});
        CHECK(opts.wallpaper.path == "/wp");
    }
    {
        const CliOptions opts = parse({"app", "--clamping", "border", "/wp"});
        CHECK(opts.wallpaper.path == "/wp");
    }
    {
        const CliOptions opts = parse({"app", "--list-properties", "/wp"});
        CHECK(opts.wallpaper.path == "/wp");
    }

    // --quiet beats --log-level; an unknown level keeps the build default.
    {
        CHECK(parse({"app", "--log-level", "warn", "/wp"}).info.log_level == LOG_LEVEL_WARN);
        CHECK(parse({"app", "--quiet", "--log-level", "debug", "/wp"}).info.log_level == LOG_LEVEL_ERROR);
        CHECK(parse({"app", "-q", "/wp"}).info.log_level == LOG_LEVEL_ERROR);
        CHECK(parse({"app", "--log-level", "loud", "/wp"}).info.log_level ==
              (DEBUG_BUILD ? LOG_LEVEL_DEBUG : LOG_LEVEL_INFO));
    }

    // --debug turns the debug options on; without it a release build ignores them and keeps the wallpaper path.
    {
        CHECK(parse({"app", "/wp"}).debug == (DEBUG_BUILD != 0));
        CHECK(parse({"app", "--debug", "/wp"}).debug);
        const CliOptions opts = parse({"app", "--layer-size", "320x180", "--disable-effects", "bloom", "/wp"});
        CHECK(opts.wallpaper.path == "/wp");
        CHECK(opts.display.layer_size == (DEBUG_BUILD ? "320x180" : ""));
        CHECK(opts.diagnostics.disable_effects == (DEBUG_BUILD ? "bloom" : ""));
    }
    {
        const CliOptions opts = parse({"app", "--debug", "--layer-size", "320x180", "--disable-particles", "/wp"});
        CHECK(opts.display.layer_size == "320x180");
        CHECK(opts.diagnostics.disable_particles);
        CHECK(opts.wallpaper.path == "/wp");
    }

#if DEBUG_BUILD
    // Only --capture-dump turns the diagnostics bundle on; the old --diagnose flag is gone.
    {
        const CliOptions opts = parse({"app", "--capture", "0.5", "--capture-dump", "/wp"});
        CHECK(opts.diagnostics.enabled);
        CHECK(opts.audio.no_audio);
    }
    {
        const CliOptions opts = parse({"app", "--capture", "0.5", "--diagnose", "/wp"});
        CHECK(!opts.diagnostics.enabled);
    }
#endif

    {
        const CliOptions opts = parse({"app", "--version", "--list-outputs", "--list-transitions", "/wp"});
        CHECK(opts.info.version && opts.display.list_outputs && opts.transition.list_transitions);
        CHECK(opts.wallpaper.path == "/wp");
    }

    {
        const CliOptions opts = parse({"app", "-l", "--disable-parallax", "--disable-mouse", "/wp"});
        CHECK(opts.wallpaper.list_properties && opts.graphics.disable_parallax && opts.graphics.disable_mouse);
        CHECK(opts.wallpaper.path == "/wp");
    }

    // --config replaces the search and is also read for log_level.
    {
        FILE* other = fopen("other.json", "w");
        CHECK(other != nullptr);
        fputs("{\"scaling_mode\":\"stretch\",\"log_level\":\"warn\"}", other);
        fclose(other);
        const CliOptions opts = parse({"app", "--config", "other.json", "/wp"});
        CHECK(opts.info.config_path == "other.json");
        CHECK(opts.graphics.scaling == Scaling::Stretch);
        CHECK(opts.info.log_level == LOG_LEVEL_WARN);
        CHECK(configPathOverride() == "other.json");
        configPathOverride().clear();
    }

    // Every spelling of the mute row sets the same silent flag.
    {
        CHECK(parse({"app", "-s", "/wp"}).audio.silent);
        CHECK(parse({"app", "--mute", "/wp"}).audio.silent);
        CHECK(parse({"app", "--no-audio", "/wp"}).audio.silent);
        CHECK(!parse({"app", "/wp"}).audio.silent);
    }

    // The transition defaults: 1000 ms and freeze.
    {
        const CliOptions opts = parse({"app", "/wp"});
        CHECK(opts.transition.duration_ms == 1000);
        const ResolvedOption* mode = findResolved(opts, "transition_mode");
        CHECK(mode && mode->value == "freeze");
        CHECK(parse({"app", "--transition-mode", "continue", "/wp"}).transition.mode == "continue");
    }

    {
        const CliOptions opts = parse({"app", "--help-json", "--version", "/wp"});
        CHECK(opts.info.help_json && opts.info.version);
        CHECK(opts.wallpaper.path == "/wp");
    }

    WindowGeometry window;
    CHECK(!parseWindowGeometry("800x450", window));
    CHECK(!parseWindowGeometry("800x0x0x450", window));
    CHECK(!parseWindowGeometry("axbxcxd", window));
    CHECK(!parseWindowGeometry("0x0x800x450x1", window));
    CHECK(!window.set);
    CHECK(parseWindowGeometry("0x0x800x450", window));
    CHECK(window.set && window.width == 800 && window.height == 450);

    chdir("/");
    {
        const auto opts = parse({"test", "--intro-zoom", "1.08", "--intro-duration", "4", "/wp"});
        CHECK(opts.graphics.intro_zoom == 1.08f && opts.graphics.intro_duration == 4.0f);
        CHECK(opts.wallpaper.path == "/wp");
        const auto invalid = parse({"test", "--intro-zoom", "nan", "--intro-duration", "-1", "/wp"});
        CHECK(invalid.graphics.intro_zoom == 1.0f && invalid.graphics.intro_duration == 4.0f);
    }
    return test::finish("cli options checks");
}
