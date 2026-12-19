#include "shared/core/plugin.h"

#include <dlfcn.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "shared/core/logger.h"
#include "shared/core/user_message.h"

namespace {
// Each name is loaded at most once; a failed load stores null so it is not retried or logged again.
std::map<std::string, void*>& loadedPlugins() {
    static std::map<std::string, void*> plugins;
    return plugins;
}

std::filesystem::path executableDirectory() {
    std::error_code error;
    const std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", error);
    return error ? std::filesystem::path() : exe.parent_path();
}

// Where to look for lib<name>.so, most specific first.
std::vector<std::filesystem::path> pluginDirectories() {
    std::vector<std::filesystem::path> directories;
    if (const char* override_dir = std::getenv("LWE_PLUGIN_DIR")) directories.emplace_back(override_dir);
    const std::filesystem::path exe_dir = executableDirectory();
    directories.push_back(exe_dir);
    directories.push_back(exe_dir / ".." / "lib");
    directories.push_back(exe_dir / ".." / "lib" / "linux-wallpaperengine");
    return directories;
}

std::filesystem::path findPlugin(const std::string& file) {
    for (const auto& directory : pluginDirectories()) {
        std::error_code error;
        const std::filesystem::path candidate = directory / file;
        if (std::filesystem::is_regular_file(candidate, error)) return candidate;
    }
    return {};
}

std::vector<std::string> searchedPluginDirectories() {
    std::vector<std::string> searched;
    for (const auto& directory : pluginDirectories()) searched.push_back(displayPath(directory.string()));
    return searched;
}
}  // namespace

void* loadPlugin(const char* name) {
    auto& plugins = loadedPlugins();
    const auto found = plugins.find(name);
    if (found != plugins.end()) return found->second;

    const std::string file = std::string("lib") + name + ".so";
    void*& handle = plugins[name];
    const std::filesystem::path path = findPlugin(file);
    if (path.empty()) {
        LOG_W("%s", userMessage("Plugin " + file + " not found; the feature it provides is disabled.",
                                "Set LWE_PLUGIN_DIR to the folder that holds " + file + ".", {},
                                kSearchedTitle, searchedPluginDirectories())
                        .c_str());
        return nullptr;
    }

    handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        LOG_W("Plugin %s failed to load: %s", path.c_str(), dlerror());
        return nullptr;
    }

    using AbiFunction = int (*)();
    const auto abi = reinterpret_cast<AbiFunction>(dlsym(handle, "lwe_plugin_abi"));
    const int plugin_abi = abi ? abi() : -1;
    if (plugin_abi != kPluginAbi) {
        LOG_W("%s",
              userMessage("Plugin " + displayPath(path.string()) +
                              " was built for another engine version (plugin ABI " + std::to_string(plugin_abi) +
                              ", engine ABI " + std::to_string(kPluginAbi) + "); it is not used.",
                          "Reinstall so the plugin and linux-wallpaperengine come from the same build.", {}, "", {})
                  .c_str());
        dlclose(handle);
        handle = nullptr;
        return nullptr;
    }

    LOG_I("Loaded plugin %s", path.c_str());
    return handle;
}

void* pluginSymbol(const char* name, const char* symbol) {
    void* handle = loadPlugin(name);
    return handle ? dlsym(handle, symbol) : nullptr;
}
