#ifndef CONTROL_COMMAND_H
#define CONTROL_COMMAND_H

#include <string>

// Runtime commands for running wallpapers: --pause, --resume and --toggle-debug-ui.
namespace control_command {

struct Options {
    bool pause = false;
    bool resume = false;
    bool toggle_debug_ui = false;
    std::string screen_root;     // -r output; empty reaches every running wallpaper
    bool has_wallpaper = false;  // a wallpaper path came with the command; it is ignored
};

// True when the command line asks for a runtime command.
bool requested(const Options& options);
// Sends the command to every matching running wallpaper and returns the process exit code.
int run(const Options& options);

}  // namespace control_command

#endif  // CONTROL_COMMAND_H
