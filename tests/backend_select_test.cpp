#include "app/platform/backend_select.h"

#include <string>

#include "test_util.h"

static BackendSelectionInput base() {
    BackendSelectionInput in;
    in.requested = Backend::Auto;
    return in;
}

static void checkSelection() {
    // 1. Sandbox always wins, even over an explicit gnome request.
    {
        BackendSelectionInput in = base();
        in.requested = Backend::Gnome;
        in.sandbox = true;
        in.has_wayland_display = true;
        in.is_gnome_session = true;
        in.wants_screen = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Window);
    }
    {
        BackendSelectionInput in = base();
        in.sandbox = true;
        in.layer_shell_ran = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Window);
    }
    // 2. Explicit window wins over a layer shell that ran.
    {
        BackendSelectionInput in = base();
        in.requested = Backend::Window;
        in.layer_shell_ran = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Window);
    }
    // 3. Explicit gnome needs no GNOME session, and beats a ran layer shell.
    {
        BackendSelectionInput in = base();
        in.requested = Backend::Gnome;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Gnome);
    }
    {
        BackendSelectionInput in = base();
        in.requested = Backend::Gnome;
        in.layer_shell_ran = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Gnome);
    }
    // 4. A layer shell that actually ran wins over auto and explicit layer-shell.
    {
        BackendSelectionInput in = base();
        in.layer_shell_ran = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::LayerShell);
    }
    {
        BackendSelectionInput in = base();
        in.requested = Backend::LayerShell;
        in.layer_shell_ran = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::LayerShell);
    }
    // 5. Explicit layer-shell with a failed probe does not fall back to gnome.
    {
        BackendSelectionInput in = base();
        in.requested = Backend::LayerShell;
        in.wants_screen = true;
        in.has_wayland_display = true;
        in.is_gnome_session = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Window);
    }
    // 6./8. Auto X11: screen requested, display present, no Wayland display.
    {
        BackendSelectionInput in = base();
        in.wants_screen = true;
        in.has_display = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::X11Desktop);
    }
    {
        BackendSelectionInput in = base();
        in.wants_screen = true;
        in.has_display = true;
        in.is_gnome_session = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::X11Desktop);
    }
    // 7. Auto GNOME on Wayland: via -r or --layer.
    {
        BackendSelectionInput in = base();
        in.wants_screen = true;
        in.has_wayland_display = true;
        in.is_gnome_session = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Gnome);
    }
    {
        BackendSelectionInput in = base();
        in.wants_layer_flag = true;
        in.has_wayland_display = true;
        in.is_gnome_session = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Gnome);
    }
    // 9. Everything else is a plain window.
    {
        BackendSelectionInput in = base();
        in.wants_screen = true;
        in.has_wayland_display = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Window);
    }
    {
        BackendSelectionInput in = base();
        in.wants_layer_flag = true;
        in.has_wayland_display = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Window);
    }
    {
        BackendSelectionInput in = base();
        in.has_wayland_display = true;
        in.is_gnome_session = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Window);
    }
    {
        BackendSelectionInput in = base();
        in.has_display = true;
        CHECK(selectDesktopBackend(in) == DesktopBackend::Window);
    }
    {
        BackendSelectionInput in = base();
        CHECK(selectDesktopBackend(in) == DesktopBackend::Window);
    }
}

static void checkGnomeSession() {
    CHECK(isGnomeSessionDesktop("GNOME", ""));
    CHECK(isGnomeSessionDesktop("Ubuntu:GNOME", ""));
    CHECK(isGnomeSessionDesktop("Ubuntu", ""));
    CHECK(isGnomeSessionDesktop("GNOME:Ubuntu", ""));
    CHECK(!isGnomeSessionDesktop("Hyprland", ""));
    CHECK(!isGnomeSessionDesktop("XGNOME", ""));
    CHECK(!isGnomeSessionDesktop("", ""));
    CHECK(isGnomeSessionDesktop("", "gnome-session-id"));
    CHECK(isGnomeSessionDesktop("Hyprland", "gnome-session-id"));
}

static void checkTitles() {
    CHECK(gnomeWindowTitle("", 1234) == "lwe-gnome::primary::1234");
    CHECK(gnomeWindowTitle("DP-4", 42) == "lwe-gnome::DP-4::42");
    CHECK(gnomeWindowTitle("HDMI-A-1", 0) == "lwe-gnome::HDMI-A-1::0");
}

int main() {
    checkSelection();
    checkGnomeSession();
    checkTitles();
    return test::finish("backend select checks");
}
