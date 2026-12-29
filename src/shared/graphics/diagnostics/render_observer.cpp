#include "render_observer.h"

#include "render_diagnostics.h"
#include "shared/core/debug_mode.h"

IRenderObserver& renderObserver() {
    static IRenderObserver noop;
    if (!lwe::debug::enabled()) return noop;
    return RenderDiagnostics::instance();
}
