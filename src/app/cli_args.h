#ifndef CLI_ARGS_H
#define CLI_ARGS_H

#include <stdio.h>

#include <map>
#include <string>
#include <vector>

// Argument scanning that does not depend on sokol_args, so it can be unit tested.
namespace cli_args {

enum class CliGroup {
    Wallpaper,
    Graphics,
    Display,
    Transition,
    Control,
    Audio,
    Web,
    Diagnostics,
    Capture,
    Particles,
    Info,
    Compatibility,
    Count
};

// Options in a Debug group row are only listed by debug builds.
enum class CliBuild { All, Debug };

// How an option's value is read by the single resolve pass in cli_options.
enum class OptionKind { Flag, String, Int, Real, Enum, Repeat };

// Whether a GUI settings page offers the option. Each row must pick one, or the build fails.
enum class SettingsPage {
    Undecided,
    Hidden,     // one-time commands, and values the GUI passes itself
    Shown,      // a change restarts the wallpaper
    ShownLive,  // a running wallpaper takes the change
};

struct CliOption {
    const char* names[5];  // nullptr-terminated spellings: {"-f", "--fps", nullptr}
    const char* value;     // nullptr => flag; else placeholder, e.g. "<n>"
    CliBuild build = CliBuild::All;
    const char* description = "";
    SettingsPage page = SettingsPage::Undecided;
    bool ignored = false;       // recognized for compatibility but reported as unsupported
    const char* key = nullptr;  // config/record key; nullptr when never bound or recorded
    OptionKind kind = OptionKind::Flag;
    const char* def = nullptr;              // default text; nullptr => not part of the resolve/record pass
    const char* choices = nullptr;          // pipe-separated Enum choices; nullptr otherwise
    std::string (*choices_fn)() = nullptr;  // pipe-separated Enum choices built from code, e.g. the transition catalog
    bool stops_without_debug = false;       // a debug-only row that ends the run when used without --debug
};

// A help section and the options it owns; options are sentinel-terminated.
struct CliGroupDef {
    CliGroup group;
    const char* title;
    const CliOption* options;
};

// The single declaration site, indexed by CliGroup; length is (int)CliGroup::Count.
const CliGroupDef* cliGroups();

enum class SettingsSection { General, Audio, Interaction, Advanced };

const char* settingsSectionId(SettingsSection section);

struct SettingsGroupDef {
    SettingsSection section;
    const char* heading;
    const char* const* keys;
};

const SettingsGroupDef* settingsGroups();
size_t settingsGroupCount();

const CliOption* optionForKey(const char* key);

// Values found on this machine, by option key, e.g. "gpu" -> GPU names. The caller fills it, so this file stays free of
// GPU code.
using DetectedChoices = std::map<std::string, std::vector<std::string>>;

// The detected values of an option; empty when there are none.
std::vector<std::string> detectedFor(const DetectedChoices& detected, const CliOption& option);

// Prints the grouped option reference, with the detected values under their option. Debug-only rows are hidden in
// release.
void printHelp(FILE* out, const DetectedChoices& detected = {});

// False for rows the running build does not list: debug-only rows in release.
bool visible(const CliOption& option);

// Options that consume the following argument unless written as --name=value.
bool takesValue(const std::string& arg);

// A debug-only option given while debug is off. Only needs lwe::debug::setEnabled() to be called first.
struct DebugOnlyUse {
    std::string spelling;  // as typed, e.g. "--layer-size"
    bool stops;            // true: the run must end with an error
};

// Debug-only options used in args; empty while lwe::debug::enabled() is true.
std::vector<DebugOnlyUse> debugOnlyUses(const std::vector<std::string>& args);

// Result of one pass over argv against the option table.
struct ScanResult {
    std::map<std::string, std::string> values;                  // key -> last value (flags excluded)
    std::map<std::string, std::vector<std::string>> repeats;    // key -> every value, in order
    std::map<std::string, std::vector<std::string>> spellings;  // key -> spellings seen, in order
    std::string positional;
    std::vector<std::string> unknown;

    bool has(const char* key) const;
    bool value(const char* key, std::string& out) const;
    std::vector<std::string> valuesFor(const char* key) const;
    bool hasSpelling(const char* key, const char* spelling) const;
};

// Scans argv once: known options bind by table key, values are consumed like
// optionValue/positional have always done, and compatibility options are
// consumed but reported in unknown.
ScanResult scan(const std::vector<std::string>& args);

bool optionValue(const std::vector<std::string>& args, const std::vector<std::string>& names, std::string& out);

std::vector<std::string> optionValues(const std::vector<std::string>& args, const std::vector<std::string>& names);

bool hasFlag(const std::vector<std::string>& args, const std::vector<std::string>& names);

std::string positional(const std::vector<std::string>& args);

// Unimplemented option-shaped arguments; values of known options are excluded.
std::vector<std::string> unknownOptions(const std::vector<std::string>& args);

}  // namespace cli_args

#endif  // CLI_ARGS_H
