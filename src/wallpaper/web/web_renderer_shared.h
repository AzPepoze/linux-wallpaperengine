#ifndef WEB_RENDERER_SHARED_H
#define WEB_RENDERER_SHARED_H

#include <stdint.h>

#include <functional>
#include <optional>
#include <string>

#include "wallpaper/web/web_ipc.h"

// Qt-free helpers shared by the web renderer backends, testable without linking Qt.
namespace web_renderer {

// The argument that makes the helper exit 0 once its Qt libraries load; the startup check sends it.
constexpr const char* kProbeArgument = "--probe";

// Builds the WE API shim; user properties and fps are embedded and applied once the document is ready.
std::string buildShimScript(const std::string& user_properties_json, int fps);

// A control-socket message decoded into Qt-free values.
enum class EventKind { None, MouseMove, MouseDown, MouseUp, Scroll, Shutdown, Pause, Resume };

struct RenderEvent {
    EventKind kind = EventKind::None;
    float x = 0.0f;  // Normalised [0, 1] within the rendered frame.
    float y = 0.0f;
    float scroll_x = 0.0f;
    float scroll_y = 0.0f;
    uint32_t button = 0;
    uint32_t modifiers = 0;
};

RenderEvent decodeInput(const WebInputMessage& msg);

// The engine's pause requests. A request that repeats the current state changes nothing.
class PauseState {
   public:
    // Returns true when the state changed.
    bool set(bool paused);
    bool paused() const;

   private:
    bool paused_ = false;
};

// Logs the lifecycle state read back after a pause; a page that is not Frozen is a warning.
void reportPauseLifecycle(const char* backend, bool frozen);

// Path to hand to the view: the directory when the entry file is index.html, so the document URL
// is the project root and History calls targeting the base URL stay on the document origin.
// Used for the file:// fallback document URL when the loopback server is unavailable.
std::string entryDirectoryPath(const std::string& html_path);

// Directory containing the entry file, with a trailing '/' (empty when html_path has no directory).
// This is the wallpaper root served by the loopback server.
std::string wallpaperRootPath(const std::string& html_path);

// Document URL on the loopback server: the root URL for an index.html entry, so base-href and
// History calls resolve on one http origin; otherwise the percent-escaped entry file name.
std::string entryHttpUrl(const std::string& html_path, uint16_t port);

// Maps a request path to a file under root ("" and "/" and trailing-slash paths get index.html
// appended); percent-decodes and normalizes "." / ".." segments. Empty when the path would
// escape root or is malformed.
std::optional<std::string> resolveServedPath(const std::string& root, const std::string& url_path);

// Content-Type for a served path, chosen by (case-insensitive) extension.
std::string mimeTypeForPath(const std::string& path);

// True when any pixel has a nonzero color channel. Alpha is ignored: a frame published before the
// page presents its first content is RGB-black with alpha set, so this separates published from painted.
// Header-inline because the host links no web_renderer_shared.cpp (both sides include this header).
inline bool frameHasVisiblePixels(const uint8_t* pixels, size_t size) {
    if (!pixels) return false;
    for (size_t i = 0; i + 2 < size; i += 4) {
        if (pixels[i] || pixels[i + 1] || pixels[i + 2]) return true;
    }
    return false;
}

// Copies a BGRA8 frame under the buffer mutex; flip_y fixes bottom-up GL readbacks.
bool publishFrame(WebFrameBuffer* frame, const uint8_t* bgra, uint32_t width, uint32_t height, bool flip_y = false);

// Zero-copy ring: the helper acquires a slot, renders, then publishes. While all slots are in flight,
// acquireDmaBuf calls keep_waiting between spins and returns -1 once it returns false.
int acquireDmaBuf(const WebFrameBuffer* frame, const std::function<bool()>& keep_waiting);
void publishDmaBuf(WebFrameBuffer* frame, uint32_t index);

}  // namespace web_renderer

#endif  // WEB_RENDERER_SHARED_H
