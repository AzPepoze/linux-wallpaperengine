#include "shared/graphics/backend/sokol/sokol_log_bridge.h"

#include <string.h>

#include <string>

#include "shared/core/logger.h"
#include "sokol_app.h"

namespace {
constexpr const char* kCategory = "SOKOL";
constexpr const char* kAppTag = "sapp";
constexpr const char* kDpiFallbackText = "No Xft.dpi X resource; using 96 DPI";

// Sokol's own level numbers: 0 panic, 1 error, 2 warning, 3 info.
constexpr uint32_t kSokolError = 1;
constexpr uint32_t kSokolWarning = 2;

log_level_t levelFromSokol(uint32_t sokol_level) {
    if (sokol_level <= kSokolError) return LOG_LEVEL_ERROR;
    if (sokol_level == kSokolWarning) return LOG_LEVEL_WARN;
    return LOG_LEVEL_INFO;
}

// Sokol built without SOKOL_DEBUG passes no text, so the item id stands in for it.
std::string textFor(const char* tag, uint32_t log_item, const char* message) {
    if (message) return message;
    return std::string(tag ? tag : "") + " item " + std::to_string(log_item);
}

// XWayland without an Xft.dpi resource: sokol falls back to 96 DPI, which is expected, not a warning.
bool isDpiFallback(const char* tag, uint32_t log_item) {
    return tag && strcmp(tag, kAppTag) == 0 && log_item == SAPP_LOGITEM_LINUX_X11_QUERY_SYSTEM_DPI_FAILED;
}
}  // namespace

void sokolLogBridge(const char* tag, uint32_t log_level, uint32_t log_item, const char* message, uint32_t, const char*,
                    void*) {
    if (isDpiFallback(tag, log_item)) {
        LOG_TAG_D(kCategory, "%s", kDpiFallbackText);
        return;
    }
    const std::string text = textFor(tag, log_item, message);
    log_msg(levelFromSokol(log_level), kCategory, "%s", text.c_str());
}
