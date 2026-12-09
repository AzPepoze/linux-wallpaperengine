#include "app/platform/backend_select.h"

DesktopBackend selectDesktopBackend(const BackendSelectionInput& in) {
    if (in.sandbox) return DesktopBackend::Window;
    if (in.requested == "window") return DesktopBackend::Window;
    if (in.requested == "gnome") return DesktopBackend::Gnome;
    if (in.layer_shell_ran) return DesktopBackend::LayerShell;
    if (in.requested == "layer-shell") return DesktopBackend::Window;
    if (in.wants_screen && in.has_display && !in.has_wayland_display) return DesktopBackend::X11Desktop;
    if ((in.wants_screen || in.wants_layer_flag) && in.has_wayland_display && in.is_gnome_session)
        return DesktopBackend::Gnome;
    if (in.wants_screen && !in.has_wayland_display && in.has_display) return DesktopBackend::X11Desktop;
    return DesktopBackend::Window;
}

bool isGnomeSessionDesktop(const std::string& xdgCurrentDesktop, const std::string& gnomeDesktopSessionId) {
    if (!gnomeDesktopSessionId.empty()) return true;
    size_t start = 0;
    while (start <= xdgCurrentDesktop.size()) {
        const size_t end = xdgCurrentDesktop.find(':', start);
        const std::string token =
            xdgCurrentDesktop.substr(start, end == std::string::npos ? end : end - start);
        if (token == "GNOME" || token == "Ubuntu") return true;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return false;
}

std::string gnomeWindowTitle(const std::string& output, int pid) {
    return "lwe-gnome::" + (output.empty() ? std::string("primary") : output) + "::" + std::to_string(pid);
}
