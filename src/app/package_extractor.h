#ifndef PACKAGE_EXTRACTOR_H
#define PACKAGE_EXTRACTOR_H

#include <string>

#include "app/cli_options.h"

struct WallpaperSource {
    std::string path;
    bool is_pkg = false;
};

WallpaperSource resolveWallpaperSource(const CliOptions& opts);

int runExtractOnly(const WallpaperSource& source, const CliOptions& opts);

std::string prepareAssetRoot(const WallpaperSource& source);

// True for a video file, a video project, or a scene package with a video texture. Reads only file headers.
bool wallpaperHasVideo(const WallpaperSource& source);

#endif  // PACKAGE_EXTRACTOR_H
