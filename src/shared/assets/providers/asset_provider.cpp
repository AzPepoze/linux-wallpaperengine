#include "asset_provider.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

#include "shared/core/vfs.h"

namespace {

// Case-insensitive fallback, miss-only: every candidate is tried exactly
// first; the walk/scan below runs only when the exact path does not exist,
// so hits keep today's behaviour and cost. A ".." component disables the
// fallback entirely (directory listings never legitimately match it), so
// the fallback cannot be used to escape the candidate's root. When several
// entries differ only by case, the lexicographically first (byte order)
// wins, keeping the choice deterministic.

std::vector<std::string> splitComponents(const std::string& path) {
    std::vector<std::string> components;
    size_t start = 0;
    while (start < path.size()) {
        const size_t slash = path.find('/', start);
        const size_t end = slash == std::string::npos ? path.size() : slash;
        if (end > start) components.push_back(path.substr(start, end - start));
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return components;
}

bool hasTraversalComponent(const std::vector<std::string>& components) {
    return std::any_of(components.begin(), components.end(),
                       [](const std::string& component) { return component == ".."; });
}

bool equalIgnoreCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}

std::string joinComponent(const std::string& current, const std::string& component) {
    if (current.empty()) return component;
    if (current.back() == '/') return current + component;
    return current + "/" + component;
}

bool copyIfFits(const std::string& value, char* out_abs_path, int max_len) {
    if (value.size() >= static_cast<size_t>(max_len)) return false;
    memcpy(out_abs_path, value.c_str(), value.size() + 1);
    return true;
}

// Walks the candidate component by component: an exact entry wins at each
// level, otherwise the first case-insensitive entry (sorted) is used.
bool resolveCaseInsensitiveFs(const std::string& candidate, std::string& out) {
    const std::vector<std::string> components = splitComponents(candidate);
    if (components.empty() || hasTraversalComponent(components)) return false;

    std::string current = !candidate.empty() && candidate.front() == '/' ? "/" : "";
    for (const std::string& component : components) {
        if (component == ".") continue;
        const std::string exact = joinComponent(current, component);
        if (access(exact.c_str(), F_OK) == 0) {
            current = exact;
            continue;
        }
        const std::string parent = current.empty() ? "." : current;
        std::vector<std::string> matches;
        std::error_code error;
        for (const std::filesystem::directory_entry& entry :
             std::filesystem::directory_iterator(parent, error)) {
            const std::string name = entry.path().filename().string();
            if (equalIgnoreCase(name, component)) matches.push_back(name);
        }
        if (error || matches.empty()) return false;
        std::sort(matches.begin(), matches.end());
        current = joinComponent(current, matches.front());
    }
    if (current.empty() || access(current.c_str(), F_OK) != 0) return false;
    out = current;
    return true;
}

// Matches the in-package relative path against the file table, entry by
// entry. Runs only on an exact miss; packages hold at most a few thousand
// files, so the linear scan costs one path comparison per entry.
bool resolveCaseInsensitiveVirtual(const std::string& candidate, std::string& out) {
    constexpr const char* kPrefix = "pkg:/";
    constexpr size_t kPrefixLen = 5;
    if (candidate.compare(0, kPrefixLen, kPrefix) != 0) return false;
    const std::string wanted = candidate.substr(kPrefixLen);
    if (wanted.empty() || hasTraversalComponent(splitComponents(wanted))) return false;

    std::vector<std::string> matches;
    vfs::forEachFile([&](const char* name) {
        if (equalIgnoreCase(wanted, name)) matches.push_back(name);
        return false;
    });
    if (matches.empty()) return false;
    std::sort(matches.begin(), matches.end());
    out = std::string(kPrefix) + matches.front();
    return vfs::exists(out.c_str());
}

bool tryExact(const std::string& candidate, char* out_abs_path, int max_len) {
    if (candidate.size() >= static_cast<size_t>(max_len)) return false;
    const bool exists = vfs::isVirtual(candidate.c_str()) ? vfs::exists(candidate.c_str())
                                                         : access(candidate.c_str(), F_OK) == 0;
    return exists && copyIfFits(candidate, out_abs_path, max_len);
}

bool tryCaseInsensitive(const std::string& candidate, char* out_abs_path, int max_len) {
    if (candidate.size() >= static_cast<size_t>(max_len)) return false;
    std::string resolved;
    const bool found = vfs::isVirtual(candidate.c_str())
                           ? resolveCaseInsensitiveVirtual(candidate, resolved)
                           : resolveCaseInsensitiveFs(candidate, resolved);
    return found && copyIfFits(resolved, out_abs_path, max_len);
}

// Every candidate is tried exactly (in the providers' original order)
// before any case-insensitive fallback runs, so a resolution that succeeded
// before returns the identical path; the fallback only ever converts a
// miss into a hit.
bool resolveCandidates(const std::vector<std::string>& candidates, char* out_abs_path, int max_len) {
    for (const std::string& candidate : candidates)
        if (tryExact(candidate, out_abs_path, max_len)) return true;
    for (const std::string& candidate : candidates)
        if (tryCaseInsensitive(candidate, out_abs_path, max_len)) return true;
    return false;
}

}  // namespace

EngineAssetProvider::EngineAssetProvider(std::string engine_path) : engine_path(std::move(engine_path)) {}

bool EngineAssetProvider::resolvePath(const char* rel_path, char* out_abs_path, int max_len) const {
    if (!rel_path || !out_abs_path || max_len <= 0 || engine_path.empty()) return false;

    std::vector<std::string> candidates = {engine_path + "/assets/" + rel_path,
                                           engine_path + "/assets/materials/" + rel_path};

    const char* filename = strrchr(rel_path, '/');
    if (filename) {
        filename++;
        if (strstr(rel_path, "materials/presets/") == rel_path) {
            char preset_name[64];
            const char* start = rel_path + 18;
            const char* end = strstr(start, ".json");
            if (end) {
                size_t len = end - start;
                if (len > 4) len -= 4;
                strncpy(preset_name, start, len);
                preset_name[len] = '\0';
                candidates.push_back(engine_path + "/assets/presets/" + preset_name + "/" + rel_path);
            }
        }
    }

    candidates.push_back(engine_path + "/" + rel_path);
    return resolveCandidates(candidates, out_abs_path, max_len);
}

WallpaperAssetProvider::WallpaperAssetProvider(std::string wallpaper_path)
    : wallpaper_path(std::move(wallpaper_path)) {}

bool WallpaperAssetProvider::resolvePath(const char* rel_path, char* out_abs_path, int max_len) const {
    if (!rel_path || !out_abs_path || max_len <= 0 || wallpaper_path.empty()) return false;

    // A virtual rel_path already carries its pkg:/ root; prefixing the
    // wallpaper root again would never match.
    std::vector<std::string> candidates;
    if (vfs::isVirtual(rel_path)) {
        candidates.push_back(rel_path);
    } else {
        candidates.push_back(wallpaper_path + "/" + rel_path);
        candidates.push_back(wallpaper_path + "/materials/" + rel_path);
    }
    return resolveCandidates(candidates, out_abs_path, max_len);
}

bool InternalAssetProvider::resolvePath(const char* rel_path, char* out_abs_path, int max_len) const {
    if (!rel_path || !out_abs_path || max_len <= 0) return false;
    if (rel_path[0] == '/') return resolveCandidates({rel_path}, out_abs_path, max_len);
    return false;
}
