#ifndef IMAGE_INSPECTOR_H
#define IMAGE_INSPECTOR_H

#include "shared/core/build_config.h"

class ImageLayer;
struct EngineContext;

namespace Inspector {
void showImageLayerInspector(EngineContext& ctx, ImageLayer& layer);
}

#endif  // IMAGE_INSPECTOR_H
