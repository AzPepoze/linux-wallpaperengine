#ifndef LAYER_INSPECTOR_H
#define LAYER_INSPECTOR_H

#include "shared/core/build_config.h"

class Layer;
struct EngineContext;

namespace Inspector {
void showLayer(EngineContext& ctx, Layer& layer);
}  // namespace Inspector

#endif  // LAYER_INSPECTOR_H
