#ifndef BACKEND_SELECT_H
#define BACKEND_SELECT_H

#include <string>

enum class DesktopBackend { LayerShell, Gnome, X11Desktop, Window };

struct BackendSelectionInput {
    std::string requested;         // resolved --backend value
    bool wants_screen = false;     // -r given
    bool wants_layer_flag = false; // --layer given
    bool sandbox = false;
    bool has_wayland_display = false;
    bool has_display = false;
    bool layer_shell_ran = false; // layer plugin actually ran
    bool is_gnome_session = false;
};

DesktopBackend selectDesktopBackend(const BackendSelectionInput& in);

// True when a colon-separated XDG_CURRENT_DESKTOP token is "GNOME" or "Ubuntu",
// or when GNOME_DESKTOP_SESSION_ID is non-empty.
bool isGnomeSessionDesktop(const std::string& xdgCurrentDesktop, const std::string& gnomeDesktopSessionId);

// "lwe-gnome::<output or primary>::<pid>"
std::string gnomeWindowTitle(const std::string& output, int pid);

#endif  // BACKEND_SELECT_H
