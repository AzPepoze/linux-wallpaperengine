#include "app/cli_args.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "shared/core/build_config.h"
#include "shared/core/debug_mode.h"
#include "test_util.h"

namespace {
std::string helpText() {
    char* buffer = nullptr;
    size_t size = 0;
    FILE* stream = open_memstream(&buffer, &size);
    CHECK(stream != nullptr);
    cli_args::printHelp(stream);
    fclose(stream);
    const std::string text(buffer, size);
    free(buffer);
    return text;
}
}  // namespace

int main() {
    using V = std::vector<std::string>;
    const V launcher = {"app",   "/wp/dir", "-r",        "DP-4",         "-f",
                        "60",    "-s",      "--scaling", "fill",         "--clamp",
                        "clamp", "--layer", "bottom",    "--assets-dir", "/engine/assets"};
    CHECK(cli_args::positional(launcher) == "/wp/dir");
    std::string value;
    CHECK(cli_args::optionValue(launcher, {"-f", "--fps"}, value) && value == "60");
    CHECK(cli_args::optionValue(launcher, {"--assets-dir"}, value) && value == "/engine/assets");
    CHECK(cli_args::optionValue(launcher, {"-r", "--screen-root"}, value) && value == "DP-4");
    CHECK(cli_args::hasFlag(launcher, {"-s", "--silent"}));
    CHECK(!cli_args::hasFlag(launcher, {"--mute"}));

    const V trailing = {"app", "--fps=30", "--assets-dir=/a", "/wp"};
    CHECK(cli_args::positional(trailing) == "/wp");
    CHECK(cli_args::optionValue(trailing, {"--fps"}, value) && value == "30");

    const V optionsOnly = {"app", "--no-ui", "--gpu", "1"};
    CHECK(cli_args::positional(optionsOnly).empty());
    CHECK(!cli_args::optionValue(optionsOnly, {"--assets-dir"}, value));

    const V keyValue = {"app", "pkg=/x.pkg", "/wp"};
    CHECK(cli_args::positional(keyValue) == "/wp");

    const V layerDebug = {"app", "--layer-size", "320x180", "--layer-anchor", "top-left", "/wp"};
    CHECK(cli_args::positional(layerDebug) == "/wp");
    CHECK(cli_args::optionValue(layerDebug, {"--layer-size"}, value) && value == "320x180");

    const V captureDump = {"app", "--capture-dump", "--disable-effects", "bloom", "/wp"};
    CHECK(cli_args::positional(captureDump) == "/wp");
    CHECK(cli_args::optionValue(captureDump, {"--disable-effects"}, value) && value == "bloom");

    const V setProps = {"app", "--set-property", "a=1", "--set-property", "b=two words", "--set-property=c=3", "/wp"};
    CHECK(cli_args::positional(setProps) == "/wp");
    const std::vector<std::string> properties = cli_args::optionValues(setProps, {"--set-property"});
    CHECK(properties.size() == 3);
    CHECK(properties[0] == "a=1");
    CHECK(properties[1] == "b=two words");
    CHECK(properties[2] == "c=3");
    CHECK(cli_args::optionValues(launcher, {"--set-property"}).empty());

    const V transition = {"app", "--transition", "crt", "--transition-duration", "500", "/wp"};
    CHECK(cli_args::positional(transition) == "/wp");
    CHECK(cli_args::optionValue(transition, {"--transition"}, value) && value == "crt");
    CHECK(cli_args::optionValue(transition, {"--transition-duration"}, value) && value == "500");

    const V mode = {"app", "--transition-mode", "freeze", "/wp"};
    CHECK(cli_args::positional(mode) == "/wp");
    CHECK(cli_args::optionValue(mode, {"--transition-mode"}, value) && value == "freeze");
    CHECK(cli_args::takesValue("--transition-mode"));

    const V devtools = {
        "app", "--web-devtools", "--web-devtools-port", "9333", "--web-devtools-browser", "chromium --app", "/wp"};
    CHECK(cli_args::positional(devtools) == "/wp");
    CHECK(cli_args::hasFlag(devtools, {"--web-devtools"}));
    CHECK(cli_args::optionValue(devtools, {"--web-devtools-port"}, value) && value == "9333");
    CHECK(cli_args::takesValue("--web-devtools-port"));
    CHECK(cli_args::optionValue(devtools, {"--web-devtools-browser"}, value) && value == "chromium --app");
    CHECK(cli_args::takesValue("--web-devtools-browser"));

    // Value detection comes from the same tables the help is built from.
    CHECK(cli_args::takesValue("--fps"));
    CHECK(cli_args::takesValue("--web-transport"));
    CHECK(cli_args::takesValue("--volume"));
    CHECK(cli_args::takesValue("--layer-size"));  // value option even in release
    CHECK(!cli_args::takesValue("--no-audio"));
    CHECK(!cli_args::takesValue("--cover"));
    CHECK(!cli_args::takesValue("--web-devtools"));

    // Compatibility flags are consumed and reported as unsupported; implemented options never are.
    const V compat = {"app",      "--dump-structure", "--noautomute", "--screenshot",
                      "shot.png", "--screen-span",    "DP-1,DP-2",    "/wp"};
    CHECK(cli_args::positional(compat) == "/wp");
    CHECK(cli_args::takesValue("--screenshot"));
    CHECK(cli_args::takesValue("--screenshot-delay"));
    const V unsupported = cli_args::unknownOptions(compat);
    CHECK(unsupported.size() == 3);
    CHECK(unsupported[0] == "--dump-structure");
    CHECK(unsupported[1] == "--noautomute");
    CHECK(unsupported[2] == "--screen-span");
    CHECK(cli_args::unknownOptions({"app", "--disable-mouse", "/wp"}).empty());

    // --screenshot is implemented now, so it is no longer reported as ignored.
    CHECK(cli_args::unknownOptions({"app", "--screenshot", "shot.png", "--screenshot-delay", "2", "/wp"}).empty());

    // Capture flags are implemented; their values are not taken as the wallpaper.
    const V capture = {"app", "--capture", "0.2,1", "--capture-dir", "/out", "--capture-dump", "/wp"};
    CHECK(cli_args::positional(capture) == "/wp");
    CHECK(cli_args::takesValue("--capture"));
    CHECK(cli_args::takesValue("--capture-every"));
    CHECK(cli_args::takesValue("--capture-dir"));
    CHECK(!cli_args::takesValue("--capture-dump"));
    CHECK(cli_args::unknownOptions(capture).empty());

    const V mixed = {"app", "--gpu", "1", "--fps=30", "--totally-new", "shot.png", "/wp"};
    const V mixed_unknown = cli_args::unknownOptions(mixed);
    CHECK(mixed_unknown.size() == 1);
    CHECK(mixed_unknown[0] == "--totally-new");
    CHECK(cli_args::unknownOptions({"app", "/wp"}).empty());

    // Help is generated by looping the groups, not written out again.
    char* help_buffer = nullptr;
    size_t help_size = 0;
    FILE* help_stream = open_memstream(&help_buffer, &help_size);
    CHECK(help_stream != nullptr);
    cli_args::printHelp(help_stream);
    fclose(help_stream);
    const std::string help(help_buffer, help_size);
    free(help_buffer);

    CHECK(help.find("Wallpaper:") != std::string::npos);
    CHECK(help.find("Graphics:") != std::string::npos);
    CHECK(help.find("Display:") != std::string::npos);
    CHECK(help.find("Transition:") != std::string::npos);
    CHECK(help.find("Control:") != std::string::npos);
    CHECK(help.find("Audio:") != std::string::npos);
    CHECK(help.find("Web:") != std::string::npos);
    CHECK(help.find("Capture:") != std::string::npos);
    CHECK(help.find("Particles:") != std::string::npos);
    CHECK(help.find("Info:") != std::string::npos);
    CHECK(help.find("--web-transport") != std::string::npos);
    CHECK(help.find("--fps") != std::string::npos);
    CHECK(help.find("--capture-every <s|frame>") != std::string::npos);
    CHECK(help.find("--capture-dir <dir>") != std::string::npos);
    CHECK(help.find("--screenshot-delay <s>") != std::string::npos);
    CHECK(help.find("Accepted for launcher compatibility; ignored") != std::string::npos);
    // Debug rows follow lwe::debug::enabled(); a debug build keeps it on, so only release shows the change.
    lwe::debug::setEnabled(false);
    const std::string release_help = helpText();
    CHECK(release_help.find("--debug") != std::string::npos);
    CHECK(release_help.find("Turn on the debug panel and debug options") != std::string::npos);
    CHECK((release_help.find("--sandbox") != std::string::npos) == (DEBUG_BUILD != 0));
    CHECK((release_help.find("--toggle-debug-ui") != std::string::npos) == (DEBUG_BUILD != 0));
    CHECK((release_help.find("--disable-effects") != std::string::npos) == (DEBUG_BUILD != 0));
    CHECK((release_help.find("--capture-dump") != std::string::npos) == (DEBUG_BUILD != 0));
    lwe::debug::setEnabled(true);
    const std::string debug_help = helpText();
    CHECK(debug_help.find("Diagnostics:") != std::string::npos);
    CHECK(debug_help.find("--sandbox") != std::string::npos);
    CHECK(debug_help.find("--toggle-debug-ui") != std::string::npos);
    CHECK(debug_help.find("--disable-effects <pattern>") != std::string::npos);
    CHECK(debug_help.find("--capture-dump") != std::string::npos);
    CHECK(debug_help.find("--layer-size <WxH>") != std::string::npos);

    // Debug-only uses without --debug: --sandbox and --toggle-debug-ui stop the run, the rest is ignored.
    lwe::debug::setEnabled(false);
    if (DEBUG_BUILD) {
        CHECK(cli_args::debugOnlyUses({"app", "--sandbox", "/wp"}).empty());
    } else {
        const std::vector<cli_args::DebugOnlyUse> sandbox = cli_args::debugOnlyUses({"app", "--sandbox", "/wp"});
        CHECK(sandbox.size() == 1 && sandbox[0].spelling == "--sandbox" && sandbox[0].stops);
        const std::vector<cli_args::DebugOnlyUse> toggle = cli_args::debugOnlyUses({"app", "--toggle-debug-ui", "/wp"});
        CHECK(toggle.size() == 1 && toggle[0].spelling == "--toggle-debug-ui" && toggle[0].stops);
        const std::vector<cli_args::DebugOnlyUse> layer =
            cli_args::debugOnlyUses({"app", "--layer-size", "320x180", "--layer-anchor", "top-left", "/wp"});
        CHECK(layer.size() == 2 && layer[0].spelling == "--layer-size" && !layer[0].stops);
        CHECK(layer[1].spelling == "--layer-anchor" && !layer[1].stops);
        const std::vector<cli_args::DebugOnlyUse> effects =
            cli_args::debugOnlyUses({"app", "--disable-effects", "bloom", "--disable-particles", "/wp"});
        CHECK(effects.size() == 2 && effects[0].spelling == "--disable-effects" && !effects[0].stops);
        CHECK(effects[1].spelling == "--disable-particles" && !effects[1].stops);
        CHECK(cli_args::positional({"app", "--disable-effects", "bloom", "--disable-particles", "/wp"}) == "/wp");
        CHECK(cli_args::positional({"app", "--layer-size", "320x180", "/wp"}) == "/wp");
    }
    lwe::debug::setEnabled(true);
    CHECK(cli_args::debugOnlyUses({"app", "--sandbox", "/wp"}).empty());
    CHECK(cli_args::debugOnlyUses({"app", "--layer-size", "320x180", "/wp"}).empty());

    CHECK(cli_args::takesValue("--config"));
    CHECK(cli_args::takesValue("--log-level"));
    CHECK(!cli_args::takesValue("--quiet"));
    CHECK(!cli_args::takesValue("--version"));
    CHECK(!cli_args::takesValue("--list-properties"));
    CHECK(!cli_args::takesValue("--disable-mouse"));
    CHECK(!cli_args::takesValue("--disable-parallax"));
    CHECK(!cli_args::takesValue("--list-outputs"));
    CHECK(!cli_args::takesValue("--list-transitions"));

    // The new flags are known, so only the launcher-ignored options are reported.
    const V known = {"app", "--version",       "--config",           "a.json",         "--log-level=warn",
                     "-l",  "--disable-mouse", "--disable-parallax", "--list-outputs", "--list-transitions",
                     "/wp"};
    CHECK(cli_args::unknownOptions(known).empty());
    CHECK(cli_args::positional(known) == "/wp");

    char* new_help = nullptr;
    size_t new_help_size = 0;
    FILE* new_help_stream = open_memstream(&new_help, &new_help_size);
    CHECK(new_help_stream != nullptr);
    cli_args::printHelp(new_help_stream);
    fclose(new_help_stream);
    const std::string new_help_text(new_help, new_help_size);
    free(new_help);
    for (const char* name : {"--version", "--config", "--log-level", "--quiet", "--list-outputs", "--list-transitions",
                             "--list-properties", "--disable-mouse", "--disable-parallax"}) {
        CHECK(new_help_text.find(name) != std::string::npos);
    }

    // The scan binds by table key in one pass.
    {
        const cli_args::ScanResult scanned =
            cli_args::scan({"app", "--fps=30", "--set-property", "a=1", "--set-property=b=2", "/wp"});
        std::string fps;
        CHECK(scanned.value("fps_limit", fps) && fps == "30");
        CHECK(scanned.valuesFor("set_property") == V({"a=1", "b=2"}));
        CHECK(scanned.positional == "/wp");
        CHECK(scanned.unknown.empty());
        CHECK(scanned.has("fps_limit"));
        CHECK(!scanned.has("volume"));
    }

    // Single-dash long aliases were dropped: they scan as unknown now.
    CHECK(cli_args::scan({"app", "-gpu", "1", "/wp"}).unknown == V({"-gpu"}));
    CHECK(cli_args::scan({"app", "-pkg", "/x.pkg", "/wp"}).unknown == V({"-pkg"}));
    CHECK(cli_args::unknownOptions({"app", "-extract-only", "/wp"}) == V({"-extract-only"}));
    CHECK(!cli_args::takesValue("-gpu"));
    CHECK(!cli_args::takesValue("-list-gpus"));
    for (const char* dropped : {", -gpu", ", -pkg", ", -extract-only", ", -extract-dir", ", -list-gpus"})
        CHECK(new_help_text.find(dropped) == std::string::npos);
    CHECK(new_help_text.find("--gpu <id>") != std::string::npos);
    CHECK(new_help_text.find("--list-gpus") != std::string::npos);

    return test::finish("cli args checks");
}
