#include "shared/core/debug_mode.h"

#include "shared/core/build_config.h"
#include "test_util.h"

int main() {
    CHECK(lwe::debug::enabled() == (DEBUG_BUILD != 0));

    lwe::debug::setEnabled(false);
    if (DEBUG_BUILD) {
        CHECK(lwe::debug::enabled());
    } else {
        CHECK(!lwe::debug::enabled());
    }
    lwe::debug::setEnabled(true);
    CHECK(lwe::debug::enabled());
    return test::finish("debug mode checks");
}
