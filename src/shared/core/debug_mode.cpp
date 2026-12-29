#include "shared/core/debug_mode.h"

#include "shared/core/build_config.h"

namespace lwe::debug {
namespace {
bool state = DEBUG_BUILD;
}  // namespace

bool enabled() {
    return state;
}

void setEnabled(bool on) {
    state = on || DEBUG_BUILD;
}

}  // namespace lwe::debug
