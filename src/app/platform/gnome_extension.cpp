#include "app/platform/gnome_extension.h"

#include <cjson/cJSON.h>
#include <spawn.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "app/platform/backend_select.h"
#include "shared/core/logger.h"

extern char** environ;

namespace {
// ============================
// Config
// ============================

const char* const kExtensionUuid = "lwe-gnome@azpepoze";
const char* const kSettingsCommand = "gsettings";
const char* const kShellSchema = "org.gnome.shell";
const char* const kEnabledListKey = "enabled-extensions";
const char* const kDisabledListKey = "disabled-extensions";
const char* const kBundledDirEnv = "LWE_GNOME_EXTENSION_DIR";
// Relative to the folder of the executable.
const char* const kBundledRelativeDir = "../share/linux-wallpaperengine/compositors/gnome/lwe-gnome@azpepoze";

// ============================
// Helpers
// ============================

std::string envText(const char* name) {
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
}

std::filesystem::path executableDirectory() {
    std::error_code error;
    const std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", error);
    return error ? std::filesystem::path() : exe.parent_path();
}

// The integer "version" in metadata.json of dir; -1 when the file or the key cannot be read.
int readExtensionVersion(const std::filesystem::path& dir) {
    std::ifstream file(dir / "metadata.json");
    if (!file) return -1;
    std::stringstream text;
    text << file.rdbuf();
    cJSON* root = cJSON_Parse(text.str().c_str());
    if (!root) return -1;
    const cJSON* version = cJSON_GetObjectItemCaseSensitive(root, "version");
    const int result = cJSON_IsNumber(version) ? version->valueint : -1;
    cJSON_Delete(root);
    return result;
}

// ============================
// Main logic
// ============================

bool gnomeSessionDetected() {
    return isGnomeSessionDesktop(envText("XDG_CURRENT_DESKTOP"), envText("GNOME_DESKTOP_SESSION_ID"));
}

// LWE_GNOME_EXTENSION_DIR when set, else the copy shipped next to the executable.
std::filesystem::path bundledExtensionDir() {
    const std::string override_dir = envText(kBundledDirEnv);
    if (!override_dir.empty()) return override_dir;
    return executableDirectory() / kBundledRelativeDir;
}

// $XDG_DATA_HOME, else $HOME/.local/share; empty when neither is set.
std::filesystem::path userDataHome() {
    const std::string xdg_data_home = envText("XDG_DATA_HOME");
    if (!xdg_data_home.empty()) return xdg_data_home;
    const std::string home = envText("HOME");
    if (home.empty()) return {};
    return std::filesystem::path(home) / ".local" / "share";
}

// Replaces the files in target with the ones in source; false when the copy fails.
bool copyExtension(const std::filesystem::path& source, const std::filesystem::path& target) {
    std::error_code error;
    std::filesystem::create_directories(target.parent_path(), error);
    if (!error) {
        std::filesystem::copy(source, target, std::filesystem::copy_options::recursive |
                                                  std::filesystem::copy_options::overwrite_existing, error);
    }
    if (error) LOG_W("[GNOME] could not copy the extension to %s: %s", target.string().c_str(), error.message().c_str());
    return !error;
}

// A GNOME Shell list setting as gsettings prints it, for example ['a@b', 'c@d']; empty when it cannot be read.
std::string readShellList(const char* key) {
    const std::string command = std::string(kSettingsCommand) + " get " + kShellSchema + " " + key + " 2>/dev/null";
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) return {};
    std::string text;
    char buffer[256];
    while (fgets(buffer, sizeof(buffer), pipe)) text += buffer;
    if (pclose(pipe) != 0) return {};
    const size_t closing = text.rfind(']');
    if (text.find('[') == std::string::npos || closing == std::string::npos) return {};
    return text.substr(0, closing + 1);
}

// Runs without a shell, so names in the list are never interpreted.
bool writeShellList(const char* key, const std::string& list) {
    std::vector<char*> argv = {const_cast<char*>(kSettingsCommand), const_cast<char*>("set"),
                               const_cast<char*>(kShellSchema), const_cast<char*>(key),
                               const_cast<char*>(list.c_str()), nullptr};
    pid_t pid = 0;
    if (posix_spawnp(&pid, kSettingsCommand, nullptr, nullptr, argv.data(), environ) != 0) return false;
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

std::string quotedUuid() {
    return std::string("'") + kExtensionUuid + "'";
}

std::string withExtension(std::string list) {
    const std::string uuid = quotedUuid();
    if (list.find(uuid) != std::string::npos) return list;
    const size_t closing = list.size() - 1;
    const bool is_empty = list[closing - 1] == '[';
    return list.insert(closing, is_empty ? uuid : ", " + uuid);
}

std::string withoutExtension(std::string list) {
    const std::string separator = ", ";
    const std::string uuid = quotedUuid();
    const size_t start = list.find(uuid);
    if (start == std::string::npos) return list;
    const size_t end = start + uuid.size();
    if (list.compare(end, separator.size(), separator) == 0) return list.erase(start, uuid.size() + separator.size());
    if (list[start - 1] == ' ') return list.erase(start - separator.size(), uuid.size() + separator.size());
    return list.erase(start, uuid.size());
}

// Edits the settings directly: `gnome-extensions enable` refuses an extension that GNOME has not loaded at login yet.
bool enableExtension() {
    const std::string enabled = readShellList(kEnabledListKey);
    const std::string disabled = readShellList(kDisabledListKey);
    if (enabled.empty() || disabled.empty()) return false;

    const std::string new_enabled = withExtension(enabled);
    const std::string new_disabled = withoutExtension(disabled);
    const bool enabled_saved = new_enabled == enabled || writeShellList(kEnabledListKey, new_enabled);
    const bool disabled_saved = new_disabled == disabled || writeShellList(kDisabledListKey, new_disabled);
    return enabled_saved && disabled_saved;
}

void logNotEnabled() {
    LOG_W("[GNOME] could not turn on the extension. After logging back in, run: gnome-extensions enable %s",
          kExtensionUuid);
}

void logInstalled(int version) {
    LOG_W("[GNOME] Installed the GNOME Shell extension (version %d). Log out and log back in, then run "
          "linux-wallpaperengine again.",
          version);
}

void logUpdated(int version) {
    LOG_W("[GNOME] Updated the GNOME Shell extension to version %d. Log out and log back in, then run "
          "linux-wallpaperengine again.",
          version);
}

}  // namespace

// ============================
// Entry point
// ============================

bool ensureGnomeExtension(bool force) {
    if (!force && !gnomeSessionDetected()) return true;

    const std::filesystem::path source = bundledExtensionDir();
    const int source_version = readExtensionVersion(source);
    if (source_version < 0) {
        LOG_W("[GNOME] extension files not found at %s; reinstall linux-wallpaperengine", source.string().c_str());
        return false;
    }

    const std::filesystem::path data_home = userDataHome();
    if (data_home.empty()) {
        LOG_W("[GNOME] neither XDG_DATA_HOME nor HOME is set; cannot install the GNOME Shell extension");
        return false;
    }
    const std::filesystem::path target = data_home / "gnome-shell" / "extensions" / kExtensionUuid;
    const bool existed = std::filesystem::exists(target);
    const int installed_version = existed ? readExtensionVersion(target) : -1;
    if (existed && installed_version >= source_version && !force) return true;

    if (!copyExtension(source, target)) return false;
    const bool enabled = enableExtension();
    if (existed) {
        logUpdated(source_version);
    } else {
        logInstalled(source_version);
    }
    if (!enabled) logNotEnabled();
    return true;
}
