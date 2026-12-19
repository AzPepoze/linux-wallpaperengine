#ifndef BACKEND_SELECT_H
#define BACKEND_SELECT_H

#include <string>

// Requested desktop backend (--backend), before environment fallbacks apply.
enum class Backend { Auto, LayerShell, Gnome, Window };

// Accepts "auto", "layer-shell", "gnome" or "window"; false for anything else.
bool parseBackend(const std::string& text, Backend& out);

// Canonical spelling, used on the command line and in logs.
const char* backendName(Backend backend);

enum class DesktopBackend { LayerShell, Gnome, X11Desktop, Window };

struct BackendSelectionInput {
    Backend requested = Backend::Auto;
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
