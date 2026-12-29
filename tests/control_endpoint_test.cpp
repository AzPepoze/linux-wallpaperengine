#include "app/control/control_endpoint.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "test_util.h"

namespace {
void touchSocket(const std::string& key) {
    std::ofstream(controlSocketPath(key)).put('\n');
}
}  // namespace

int main() {
    CHECK(controlKey("DP-4", "") == "DP-4");
    CHECK(controlKey("", "") == "window");
    CHECK(controlKey("", "bottom") == "window-bottom");
    CHECK(controlKey("HDMI-A-1", "overlay") == "HDMI-A-1-overlay");
    // Slashes and spaces must not survive into a filename.
    const std::string key = controlKey("a/b c", "top");
    CHECK(key.find('/') == std::string::npos);
    CHECK(key.find(' ') == std::string::npos);

    setenv("XDG_RUNTIME_DIR", "/run/user/1000", 1);
    CHECK(controlSocketPath("DP-4") == "/run/user/1000/linux-wallpaperengine/DP-4.sock");
    unsetenv("XDG_RUNTIME_DIR");
    CHECK(controlSocketPath("window") == "/tmp/linux-wallpaperengine/window.sock");

    char runtime_template[] = "/tmp/lwe-endpoint-test-XXXXXX";
    const char* runtime_dir = mkdtemp(runtime_template);
    CHECK(runtime_dir != nullptr);
    if (!runtime_dir) return test::finish("control endpoint checks");
    setenv("XDG_RUNTIME_DIR", runtime_dir, 1);
    CHECK(controlTargets("DP-1").empty());
    CHECK(controlTargets("").empty());

    std::filesystem::create_directories(controlSocketDir());
    touchSocket("DP-1");
    touchSocket("DP-1-bottom");
    touchSocket("DP-10");
    const std::vector<std::string> dp1 = controlTargets("DP-1");
    CHECK((dp1 == std::vector<std::string>{"DP-1", "DP-1-bottom"}));
    CHECK((controlTargets("DP-10") == std::vector<std::string>{"DP-10"}));
    CHECK((controlTargets("") == std::vector<std::string>{"DP-1", "DP-1-bottom", "DP-10"}));

    std::filesystem::remove_all(runtime_dir);
    unsetenv("XDG_RUNTIME_DIR");
    return test::finish("control endpoint checks");
}
