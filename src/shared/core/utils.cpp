#include "utils.h"

#include <cjson/cJSON.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <set>
#include <string>
#include <vector>

#include "config.h"
#include "config_candidates.h"
#include "logger.h"
#include "vfs.h"

namespace {
// How much of the text after a JSON syntax error is quoted in the warning.
constexpr size_t kErrorContextChars = 40;

bool hasEngineAssets(const std::string& path) {
    if (path.empty()) return false;
    return access((path + "/assets").c_str(), F_OK) == 0;
}

void copyPath(char* out_path, size_t max_len, const char* path) {
    if (!out_path || max_len == 0 || !path) return;
    strncpy(out_path, path, max_len - 1);
    out_path[max_len - 1] = '\0';
}

// Warns once per path per run; a malformed config.json is skipped, not fatal.
cJSON* parseConfigJson(const char* text, const std::string& path) {
    cJSON* json = cJSON_Parse(text);
    if (json) return json;
    static std::set<std::string> warned;
    if (warned.insert(path).second) {
        const char* error = cJSON_GetErrorPtr();
        const std::string near = error ? std::string(error, strnlen(error, kErrorContextChars)) : "";
        LOG_W("Ignoring %s: not valid JSON near: %s", path.c_str(), near.c_str());
    }
    return nullptr;
}

// Reads and parses one config.json candidate; nullptr when it is missing or malformed.
cJSON* readConfigJson(const std::string& path) {
    char* text = read_file_to_string(path.c_str());
    if (!text) return nullptr;
    cJSON* json = parseConfigJson(text, path);
    free(text);
    return json;
}

// Accepts either the install root or its assets/ folder; records every path it checks.
std::string engineRootFromAssetsDir(const std::string& dir, std::vector<std::string>& searched) {
    if (dir.empty()) return "";
    std::string path = dir;
    while (path.size() > 1 && path.back() == '/') path.pop_back();
    searched.push_back(path);
    if (hasEngineAssets(path)) return path;
    const size_t slash = path.rfind('/');
    if (slash == std::string::npos || path.compare(slash + 1, std::string::npos, "assets") != 0) return "";
    const std::string root = path.substr(0, slash);
    searched.push_back(root);
    return hasEngineAssets(root) ? root : "";
}

std::string engineRootFromEnv(std::vector<std::string>& searched) {
    const char* env_path = getenv("WALLPAPER_ENGINE_PATH");
    if (!env_path || !env_path[0]) return "";
    searched.push_back(env_path);
    return hasEngineAssets(env_path) ? env_path : "";
}

// The first config.json whose engine_path names a real install wins.
std::string engineRootFromConfig(std::vector<std::string>& searched) {
    for (const std::string& cfg : configCandidates()) {
        cJSON* config_json = readConfigJson(cfg);
        if (!config_json) continue;
        std::string root;
        cJSON* path = cJSON_GetObjectItemCaseSensitive(config_json, "engine_path");
        if (cJSON_IsString(path)) {
            searched.push_back(path->valuestring);
            if (hasEngineAssets(path->valuestring)) root = path->valuestring;
        }
        cJSON_Delete(config_json);
        if (!root.empty()) return root;
    }
    return "";
}

std::string engineRootFromSteam(std::vector<std::string>& searched) {
    const char* home = getenv("HOME");
    const std::string home_str = home ? home : "";
    for (const auto& path : Config::kEngineSearchPaths) {
        std::string full_path = path;
        if (full_path.find("~/") == 0 && !home_str.empty()) full_path.replace(0, 1, home_str);
        searched.push_back(full_path);
        if (hasEngineAssets(full_path)) return full_path;
    }
    return "";
}
}  // namespace

char* read_file_to_string(const char* path) {
    if (vfs::isVirtual(path)) {
        const uint8_t* data = nullptr;
        size_t size = 0;
        if (!vfs::find(path, data, size)) return NULL;
        char* buf = (char*)malloc(size + 1);
        if (!buf) return NULL;
        memcpy(buf, data, size);
        buf[size] = '\0';
        return buf;
    }
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* buf = (char*)malloc(size + 1);
    if (buf) {
        size_t n = fread(buf, 1, size, f);
        buf[n] = '\0';
    }
    fclose(f);
    return buf;
}

bool find_engine_path(const std::string& assets_dir, std::string& engine_path, std::vector<std::string>& searched) {
    engine_path = engineRootFromAssetsDir(assets_dir, searched);
    if (!engine_path.empty()) {
        LOG_I("Using Wallpaper Engine assets from --assets-dir: %s", engine_path.c_str());
        return true;
    }
    engine_path = engineRootFromEnv(searched);
    if (!engine_path.empty()) {
        LOG_I("Found Wallpaper Engine at: %s (from WALLPAPER_ENGINE_PATH)", engine_path.c_str());
        return true;
    }
    engine_path = engineRootFromConfig(searched);
    if (!engine_path.empty()) {
        LOG_I("Found Wallpaper Engine at: %s (from config.json engine_path)", engine_path.c_str());
        return true;
    }
    engine_path = engineRootFromSteam(searched);
    if (!engine_path.empty()) {
        LOG_I("Found Wallpaper Engine at: %s", engine_path.c_str());
        return true;
    }
    return false;
}

void detect_default_wallpaper(char* out_path, size_t max_len) {
    if (!out_path || max_len == 0) return;

    const char* env_keys[] = {"DEFAULT_WALLPAPER_PATH", "WALLPAPER_PATH"};
    for (const char* env_key : env_keys) {
        const char* env_val = getenv(env_key);
        if (env_val && env_val[0] != '\0' && access(env_val, F_OK) == 0) {
            copyPath(out_path, max_len, env_val);
            LOG_I("Found default wallpaper at: %s (from %s)", out_path, env_key);
            return;
        }
    }

    for (const std::string& cfg : configCandidates()) {
        cJSON* config_json = readConfigJson(cfg);
        if (!config_json) continue;
        cJSON* path = cJSON_GetObjectItemCaseSensitive(config_json, "default_wallpaper");
        if (!path) {
            path = cJSON_GetObjectItemCaseSensitive(config_json, "wallpaper_path");
        }
        if (cJSON_IsString(path) && path->valuestring[0] != '\0' && access(path->valuestring, F_OK) == 0) {
            copyPath(out_path, max_len, path->valuestring);
            LOG_I("Found default wallpaper at: %s (from %s)", out_path, cfg.c_str());
            cJSON_Delete(config_json);
            return;
        }
        cJSON_Delete(config_json);
    }
}
