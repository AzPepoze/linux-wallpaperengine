#ifndef CONTROL_ENDPOINT_H
#define CONTROL_ENDPOINT_H

#include <string>
#include <vector>

// Filesystem-safe identifier for the control socket of one display/surface.
std::string controlKey(const std::string& screen_root, const std::string& layer);

// Directory that holds all control sockets: $XDG_RUNTIME_DIR/linux-wallpaperengine, or /tmp.
std::string controlSocketDir();

std::string controlSocketPath(const std::string& key);

// Keys of the running sockets a request for `screen_root` reaches; empty root means every socket.
std::vector<std::string> controlTargets(const std::string& screen_root);

#endif  // CONTROL_ENDPOINT_H
