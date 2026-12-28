#include "app/control/control_endpoint.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <system_error>

namespace {
bool isSafe(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
           c == '-';
}

bool socketFileExists(const std::string& key) {
    std::error_code ec;
    return std::filesystem::exists(controlSocketPath(key), ec);
}

std::vector<std::string> socketKeysForDisplay(const std::string& screen_root) {
    std::vector<std::string> keys;
    const std::string layers[] = {"", "background", "bottom", "top", "overlay"};
    for (const std::string& layer : layers) {
        const std::string key = controlKey(screen_root, layer);
        if (socketFileExists(key)) keys.push_back(key);
    }
    return keys;
}

std::vector<std::string> allSocketKeys() {
    std::vector<std::string> keys;
    const std::string dir = controlSocketDir();
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, ec);
    const std::filesystem::directory_iterator end;
    for (; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == ".sock") keys.push_back(it->path().stem().string());
    }
    std::sort(keys.begin(), keys.end());
    return keys;
}
}  // namespace

std::string controlKey(const std::string& screen_root, const std::string& layer) {
    std::string key = screen_root.empty() ? "window" : screen_root;
    if (!layer.empty()) key += "-" + layer;
    for (char& c : key) {
        if (!isSafe(c)) c = '-';
    }
    return key;
}

std::string controlSocketDir() {
    const char* xdg = std::getenv("XDG_RUNTIME_DIR");
    const std::string base = (xdg && xdg[0]) ? xdg : "/tmp";
    return base + "/linux-wallpaperengine";
}

std::string controlSocketPath(const std::string& key) {
    return controlSocketDir() + "/" + key + ".sock";
}

std::vector<std::string> controlTargets(const std::string& screen_root) {
    if (screen_root.empty()) return allSocketKeys();
    return socketKeysForDisplay(screen_root);
}
