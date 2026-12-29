#ifndef CONTROL_COMMAND_H
#define CONTROL_COMMAND_H

#include <string>

namespace control_command {

struct Options {
    bool pause = false;
    bool resume = false;
    bool toggle_debug_ui = false;
    std::string screen_root;
    bool has_wallpaper = false;
};

bool requested(const Options& options);
int run(const Options& options);

}  // namespace control_command

#endif  // CONTROL_COMMAND_H
