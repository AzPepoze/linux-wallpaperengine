#include "app/platform/backend_select.h"

bool parseBackend(const std::string& text, Backend& out) {
    if (text == "auto") {
        out = Backend::Auto;
    } else if (text == "layer-shell") {
        out = Backend::LayerShell;
    } else if (text == "gnome") {
        out = Backend::Gnome;
    } else if (text == "window") {
        out = Backend::Window;
    } else {
        return false;
    }
    return true;
}

const char* backendName(Backend backend) {
    switch (backend) {
        case Backend::LayerShell:
            return "layer-shell";
        case Backend::Gnome:
            return "gnome";
        case Backend::Window:
            return "window";
        case Backend::Auto:
            break;
    }
    return "auto";
}

DesktopBackend selectDesktopBackend(const BackendSelectionInput& in) {
    if (in.sandbox) return DesktopBackend::Window;
    if (in.requested == Backend::Window) return DesktopBackend::Window;
    if (in.requested == Backend::Gnome) return DesktopBackend::Gnome;
    if (in.layer_shell_ran) return DesktopBackend::LayerShell;
    if (in.requested == Backend::LayerShell) return DesktopBackend::Window;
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
