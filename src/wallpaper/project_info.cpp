#include "wallpaper/project_info.h"

#include <cjson/cJSON.h>
#include <dirent.h>
#include <strings.h>
#include <unistd.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include "shared/core/vfs.h"

namespace {
bool exists(const std::string& path) {
    return vfs::exists(path.c_str());
}

std::string readFile(const std::string& path) {
    std::vector<uint8_t> bytes;
    if (vfs::isVirtual(path.c_str())) {
        if (!vfs::readAll(path.c_str(), bytes)) return "";
        return std::string(bytes.begin(), bytes.end());
    }
    std::ifstream file(path, std::ios::binary);
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

const char* jsonString(cJSON* root, const char* key) {
    cJSON* item = cJSON_GetObjectItemCaseSensitive(root, key);
    return (cJSON_IsString(item) && item->valuestring && item->valuestring[0] != '\0') ? item->valuestring : nullptr;
}

std::string findVideoInDirectory(const std::string& directory) {
    if (vfs::isVirtual((directory + "/").c_str())) {
        std::string found;
        vfs::forEachFile([&](const char* name) {
            if (strchr(name, '/') || !isVideoFile(name)) return false;
            found = directory + "/" + name;
            return true;
        });
        return found;
    }
    DIR* dir = opendir(directory.c_str());
    if (!dir) return "";
    std::string found;
    while (struct dirent* entry = readdir(dir)) {
        if (isVideoFile(entry->d_name)) {
            found = directory + "/" + entry->d_name;
            break;
        }
    }
    closedir(dir);
    return found;
}

// Returns true when project.json alone decides the outcome.
bool applyProjectJson(const std::string& directory, ProjectInfo& info) {
    const std::string json_text = readFile(directory + "/project.json");
    cJSON* root = json_text.empty() ? nullptr : cJSON_Parse(json_text.c_str());
    if (!root) return false;

    if (const char* title = jsonString(root, "title")) info.title = title;
    info.video = parseVideoProperties(root);
    const char* type = jsonString(root, "type");
    const bool is_web = type && strcasecmp(type, "web") == 0;
    bool decided = false;
    if (type && !is_web && strcasecmp(type, "scene") != 0 && strcasecmp(type, "video") != 0) {
        info.type = ProjectType::Unsupported;
        info.type_name = type;
        decided = true;
    } else if (const char* file = jsonString(root, "file")) {
        const std::string target = directory + "/" + file;
        const bool is_scene_type = !type || strcasecmp(type, "scene") == 0;
        // scene.json lives inside scene.pkg until the package is mounted.
        const bool packed_scene = !exists(target) && is_scene_type && exists(directory + "/scene.pkg");
        if (exists(target) || packed_scene) {
            info.root = directory;
            info.entry = target;
            info.type = is_web                        ? ProjectType::Web
                        : isVideoFile(target.c_str()) ? ProjectType::Video
                                                      : ProjectType::Scene;
            decided = true;
        }
    }
    cJSON_Delete(root);
    return decided;
}
}  // namespace

bool isVideoFile(const char* path) {
    if (!path) return false;
    const char* ext = strrchr(path, '.');
    if (!ext) return false;
    return (strcasecmp(ext, ".mp4") == 0 || strcasecmp(ext, ".webm") == 0 || strcasecmp(ext, ".mkv") == 0 ||
            strcasecmp(ext, ".avi") == 0 || strcasecmp(ext, ".mov") == 0 || strcasecmp(ext, ".wmv") == 0);
}

bool isPackageFile(const std::string& path) {
    return path.size() >= 4 && path.compare(path.size() - 4, 4, ".pkg") == 0;
}

std::string presetBaseRoot(const std::string& path) {
    if (path.empty() || exists(path + "/scene.json")) return "";
    const std::string json_text = readFile(path + "/project.json");
    cJSON* root = json_text.empty() ? nullptr : cJSON_Parse(json_text.c_str());
    if (!root) return "";

    std::string base;
    const cJSON* preset = cJSON_GetObjectItemCaseSensitive(root, "preset");
    const char* dependency = jsonString(root, "dependency");
    if (cJSON_IsObject(preset) && dependency) {
        std::filesystem::path folder = std::filesystem::path(path).lexically_normal();
        if (folder.filename().empty()) folder = folder.parent_path();
        base = (folder.parent_path() / dependency).string();
    }
    cJSON_Delete(root);
    return exists(base + "/project.json") ? base : "";
}

std::string contentRoot(const std::string& path) {
    const std::string base = presetBaseRoot(path);
    return base.empty() ? path : base;
}

ProjectInfo ProjectInfo::detect(const std::string& path) {
    ProjectInfo info;
    info.root = path;
    if (path.empty()) return info;

    if (isVideoFile(path.c_str()) && exists(path)) {
        info.type = ProjectType::Video;
        info.entry = path;
        return info;
    }

    const std::string base = presetBaseRoot(path);
    if (!base.empty()) {
        info = detect(base);
        info.preset_root = path;
        return info;
    }

    const std::string scene_path = path + "/scene.json";
    const bool has_scene = exists(scene_path);
    if (exists(path + "/project.json")) {
        ProjectInfo from_project = info;
        const bool decided = applyProjectJson(path, from_project);
        if (!has_scene && decided) return from_project;
        info.title = from_project.title;
        info.video = from_project.video;
    }
    if (has_scene) {
        info.type = ProjectType::Scene;
        info.entry = scene_path;
        return info;
    }

    const std::string video = findVideoInDirectory(path);
    if (!video.empty()) {
        info.type = ProjectType::Video;
        info.entry = video;
    }
    return info;
}
