#ifndef UTILS_H
#define UTILS_H

#include <stdbool.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

char* read_file_to_string(const char* path);
void detect_default_wallpaper(char* out_path, size_t max_len);

#ifdef __cplusplus
}

#include <string>
#include <vector>

// Finds the Wallpaper Engine install: --assets-dir, WALLPAPER_ENGINE_PATH, config.json "engine_path", then Steam.
// Every path tried is appended to `searched`, so a failure can say where it looked.
bool find_engine_path(const std::string& assets_dir, std::string& engine_path, std::vector<std::string>& searched);
#endif

#endif  // UTILS_H
