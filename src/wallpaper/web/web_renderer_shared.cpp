#include "wallpaper/web/web_renderer_shared.h"

#include <sched.h>
#include <stdio.h>
#include <string.h>

#include <vector>

namespace web_renderer {

namespace {

// @FPS@ and @USER_PROPS@ are substituted by buildShimScript.
const char* kShimTemplate = R"JS(
(function () {
    if (window.__lweShimInstalled) return;
    window.__lweShimInstalled = true;

    // Seed the properties the moment the page registers its listener, not only on the
    // timers below: services constructed after registration read the stored values in
    // their constructors, and a first batch delivered to a half-built page can make a
    // subscriber throw and be dropped before later applies can reach it.
    var listener = window.wallpaperPropertyListener || {};
    var seededListener = null;
    var seeding = false;
    function applyToListener(l) {
        if (seeding || !l || l === seededListener || typeof l.applyUserProperties !== 'function') return;
        seededListener = l;
        seeding = true;
        try {
            if (typeof l.applyGeneralProperties === 'function') l.applyGeneralProperties({"fps":@FPS@});
        } catch (e) {}
        try {
            l.applyUserProperties(@USER_PROPS@);
        } catch (e) {}
        seeding = false;
    }
    try {
        Object.defineProperty(window, 'wallpaperPropertyListener', {
            configurable: true,
            enumerable: true,
            get: function () {
                return listener;
            },
            set: function (v) {
                listener = v;
                applyToListener(v);
            },
        });
    } catch (e) {
        try {
            window.wallpaperPropertyListener = listener;
        } catch (e) {}
    }

    window.__lweAudioCallback = null;
    window.wallpaperRegisterAudioListener = function (cb) {
        window.__lweAudioCallback = (typeof cb === 'function') ? cb : null;
    };
    setInterval(function () {
        if (window.__lweAudioCallback) window.__lweAudioCallback(new Float32Array(128));
    }, 33);

    var noop = function () {};
    window.wallpaperRegisterMediaStatusListener = window.wallpaperRegisterMediaStatusListener || noop;
    window.wallpaperRegisterMediaPropertiesListener = window.wallpaperRegisterMediaPropertiesListener || noop;
    window.wallpaperRegisterMediaThumbnailListener = window.wallpaperRegisterMediaThumbnailListener || noop;
    window.wallpaperRegisterMediaPlaybackListener = window.wallpaperRegisterMediaPlaybackListener || noop;
    window.wallpaperRegisterMediaTimelineListener = window.wallpaperRegisterMediaTimelineListener || noop;

    window.__lweApplyUserProperties = function (props) {
        var l = window.wallpaperPropertyListener;
        if (l && typeof l.applyUserProperties === 'function') l.applyUserProperties(props);
    };
    window.__lweApplyGeneralProperties = function (props) {
        var l = window.wallpaperPropertyListener;
        if (l && typeof l.applyGeneralProperties === 'function') l.applyGeneralProperties(props);
    };

    function applyDefaults() {
        window.__lweApplyGeneralProperties({"fps":@FPS@});
        window.__lweApplyUserProperties(@USER_PROPS@);
    }
    document.addEventListener('DOMContentLoaded', function () { setTimeout(applyDefaults, 150); });
    window.addEventListener('load', function () { setTimeout(applyDefaults, 150); });
})();
)JS";

void replaceAll(std::string& text, const std::string& from, const std::string& to) {
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
}

}  // namespace

std::string buildShimScript(const std::string& user_properties_json, int fps) {
    std::string script = kShimTemplate;
    replaceAll(script, "@FPS@", std::to_string(fps));
    replaceAll(script, "@USER_PROPS@", user_properties_json.empty() ? "{}" : user_properties_json);
    return script;
}

RenderEvent decodeInput(const WebInputMessage& msg) {
    RenderEvent event;
    event.x = msg.x;
    event.y = msg.y;
    event.scroll_x = msg.scroll_x;
    event.scroll_y = msg.scroll_y;
    event.button = msg.button;
    event.modifiers = msg.modifiers;

    switch (msg.type) {
        case WEB_INPUT_MOUSE_MOVE:
            event.kind = EventKind::MouseMove;
            break;
        case WEB_INPUT_MOUSE_DOWN:
            event.kind = EventKind::MouseDown;
            break;
        case WEB_INPUT_MOUSE_UP:
            event.kind = EventKind::MouseUp;
            break;
        case WEB_INPUT_MOUSE_SCROLL:
            event.kind = EventKind::Scroll;
            break;
        case WEB_INPUT_SHUTDOWN:
            event.kind = EventKind::Shutdown;
            break;
        case WEB_INPUT_PAUSE:
            event.kind = EventKind::Pause;
            break;
        case WEB_INPUT_RESUME:
            event.kind = EventKind::Resume;
            break;
        default:
            event.kind = EventKind::None;
            break;
    }
    return event;
}

std::string entryDirectoryPath(const std::string& html_path) {
    const std::string name = "index.html";
    if (html_path.size() > name.size() && html_path.compare(html_path.size() - name.size(), name.size(), name) == 0 &&
        html_path[html_path.size() - name.size() - 1] == '/')
        return html_path.substr(0, html_path.size() - name.size());
    return html_path;
}

std::string wallpaperRootPath(const std::string& html_path) {
    const size_t slash = html_path.rfind('/');
    if (slash == std::string::npos) return "";
    return html_path.substr(0, slash + 1);
}

namespace {

bool isUnreserved(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
           c == '_' || c == '~';
}

std::string escapePathSegment(const std::string& segment) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    for (const char c : segment) {
        if (isUnreserved(c)) {
            out += c;
        } else {
            const auto byte = static_cast<unsigned char>(c);
            out += '%';
            out += kHex[byte >> 4];
            out += kHex[byte & 0xF];
        }
    }
    return out;
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::optional<std::string> percentDecode(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '%') {
            out += text[i];
            continue;
        }
        if (i + 2 >= text.size()) return std::nullopt;
        const int hi = hexValue(text[i + 1]);
        const int lo = hexValue(text[i + 2]);
        if (hi < 0 || lo < 0) return std::nullopt;
        out += static_cast<char>((hi << 4) | lo);
        i += 2;
    }
    return out;
}

std::string lowerAscii(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
}

}  // namespace

std::string entryHttpUrl(const std::string& html_path, uint16_t port) {
    std::string url = "http://127.0.0.1:" + std::to_string(port);
    const size_t slash = html_path.rfind('/');
    const std::string name = slash == std::string::npos ? html_path : html_path.substr(slash + 1);
    if (name.empty() || name == "index.html") return url + "/";
    return url + "/" + escapePathSegment(name);
}

std::optional<std::string> resolveServedPath(const std::string& root, const std::string& url_path) {
    const std::string raw = url_path.substr(0, url_path.find_first_of("?#"));
    const std::optional<std::string> decoded = percentDecode(raw);
    if (!decoded || decoded->find('\0') != std::string::npos) return std::nullopt;

    const bool want_index = decoded->empty() || decoded->back() == '/';
    std::vector<std::string> segments;
    size_t pos = 0;
    while (pos <= decoded->size()) {
        const size_t slash = decoded->find('/', pos);
        const std::string segment = decoded->substr(pos, slash == std::string::npos ? std::string::npos : slash - pos);
        if (segment == "..") {
            if (segments.empty()) return std::nullopt;
            segments.pop_back();
        } else if (!segment.empty() && segment != ".") {
            segments.push_back(segment);
        }
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }

    std::string root_norm = root;
    if (!root_norm.empty() && root_norm.back() != '/') root_norm += '/';
    std::string path = root_norm;
    for (size_t i = 0; i < segments.size(); ++i) {
        if (i > 0) path += '/';
        path += segments[i];
    }
    if (want_index) {
        if (!path.empty() && path.back() != '/') path += '/';
        path += "index.html";
    }
    return path;
}

std::string mimeTypeForPath(const std::string& path) {
    const size_t slash = path.rfind('/');
    const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos || dot + 1 >= name.size()) return "application/octet-stream";
    const std::string ext = lowerAscii(name.substr(dot + 1));

    if (ext == "html" || ext == "htm") return "text/html; charset=utf-8";
    if (ext == "js" || ext == "mjs") return "text/javascript; charset=utf-8";
    if (ext == "css") return "text/css; charset=utf-8";
    if (ext == "json" || ext == "map") return "application/json; charset=utf-8";
    if (ext == "txt") return "text/plain; charset=utf-8";
    if (ext == "xml") return "application/xml; charset=utf-8";
    if (ext == "wasm") return "application/wasm";
    if (ext == "png") return "image/png";
    if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
    if (ext == "gif") return "image/gif";
    if (ext == "svg") return "image/svg+xml";
    if (ext == "ico") return "image/x-icon";
    if (ext == "webp") return "image/webp";
    if (ext == "bmp") return "image/bmp";
    if (ext == "avif") return "image/avif";
    if (ext == "woff") return "font/woff";
    if (ext == "woff2") return "font/woff2";
    if (ext == "ttf") return "font/ttf";
    if (ext == "otf") return "font/otf";
    if (ext == "mp4") return "video/mp4";
    if (ext == "webm") return "video/webm";
    if (ext == "mov") return "video/quicktime";
    if (ext == "mp3") return "audio/mpeg";
    if (ext == "wav") return "audio/wav";
    if (ext == "ogg") return "audio/ogg";
    if (ext == "pdf") return "application/pdf";
    return "application/octet-stream";
}

bool publishFrame(WebFrameBuffer* frame, const uint8_t* bgra, uint32_t width, uint32_t height, bool flip_y) {
    if (!frame || !bgra || width == 0 || height == 0) return false;
    if (frame->width != width || frame->height != height) return false;

    uint8_t* pixels = reinterpret_cast<uint8_t*>(frame) + sizeof(WebFrameBuffer);
    const size_t stride = static_cast<size_t>(width) * 4;

    pthread_mutex_lock(&frame->mutex);
    for (uint32_t row = 0; row < height; ++row) {
        const uint32_t src_row = flip_y ? (height - 1 - row) : row;
        memcpy(pixels + static_cast<size_t>(row) * stride, bgra + static_cast<size_t>(src_row) * stride, stride);
    }
    ++frame->frame_counter;
    pthread_mutex_unlock(&frame->mutex);
    return true;
}

bool PauseState::set(bool paused) {
    if (paused == paused_) return false;
    paused_ = paused;
    return true;
}

bool PauseState::paused() const {
    return paused_;
}

void reportPauseLifecycle(const char* backend, bool frozen) {
    if (frozen) {
        fprintf(stderr, "web renderer: %s backend paused, lifecycle Frozen\n", backend);
    } else {
        fprintf(stderr, "web renderer: WARN %s backend paused, lifecycle not Frozen\n", backend);
    }
}

int acquireDmaBuf(const WebFrameBuffer* frame, const std::function<bool()>& keep_waiting) {
    const uint32_t count = frame->buffer_count ? frame->buffer_count : kWebDmaBufBuffers;
    for (;;) {
        const uint64_t published = frame->published_frame.load(std::memory_order_acquire);
        const uint64_t consumed = frame->consumed_frame.load(std::memory_order_acquire);
        if (published - consumed < count) return static_cast<int>(published % count);
        if (!keep_waiting()) return -1;
        sched_yield();
    }
}

void publishDmaBuf(WebFrameBuffer* frame, uint32_t index) {
    frame->published_index.store(index, std::memory_order_relaxed);
    frame->published_frame.fetch_add(1, std::memory_order_release);
}

}  // namespace web_renderer
