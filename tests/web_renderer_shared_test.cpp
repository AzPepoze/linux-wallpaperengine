#include "wallpaper/web/web_renderer_shared.h"

#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <string>
#include <vector>

#include "test_util.h"
#include "wallpaper/web/web_dmabuf_ipc.h"
#include "wallpaper/web/web_ipc.h"
#include "wallpaper/web/web_transport.h"

int main() {
    // The shim embeds the properties and applies them itself.
    const std::string shim = web_renderer::buildShimScript("{\"a\":{\"value\":1}}", 30);
    CHECK(shim.find("wallpaperRegisterAudioListener") != std::string::npos);
    CHECK(shim.find("Object.defineProperty(window, 'wallpaperPropertyListener'") != std::string::npos);
    CHECK(shim.find("{\"a\":{\"value\":1}}") != std::string::npos);
    CHECK(shim.find("\"fps\":30") != std::string::npos);

    WebInputMessage m = {};
    m.type = WEB_INPUT_MOUSE_MOVE;
    m.x = 0.25f;
    m.y = 0.5f;
    CHECK(web_renderer::decodeInput(m).kind == web_renderer::EventKind::MouseMove);
    CHECK(web_renderer::decodeInput(m).x == 0.25f);
    CHECK(web_renderer::decodeInput(m).y == 0.5f);
    m.type = WEB_INPUT_MOUSE_DOWN;
    m.button = 1;
    CHECK(web_renderer::decodeInput(m).kind == web_renderer::EventKind::MouseDown);
    CHECK(web_renderer::decodeInput(m).button == 1);
    m.type = WEB_INPUT_MOUSE_UP;
    CHECK(web_renderer::decodeInput(m).kind == web_renderer::EventKind::MouseUp);
    m.type = WEB_INPUT_MOUSE_SCROLL;
    m.scroll_y = -1.0f;
    CHECK(web_renderer::decodeInput(m).kind == web_renderer::EventKind::Scroll);
    CHECK(web_renderer::decodeInput(m).scroll_y == -1.0f);
    m.type = WEB_INPUT_SHUTDOWN;
    CHECK(web_renderer::decodeInput(m).kind == web_renderer::EventKind::Shutdown);
    m.type = 999;
    CHECK(web_renderer::decodeInput(m).kind == web_renderer::EventKind::None);

    std::vector<uint8_t> storage(sizeof(WebFrameBuffer) + 16);
    std::memset(storage.data(), 0, storage.size());
    auto* fb = reinterpret_cast<WebFrameBuffer*>(storage.data());
    fb->width = 2;
    fb->height = 2;
    fb->pixel_format = 1;
    pthread_mutex_init(&fb->mutex, nullptr);
    std::vector<uint8_t> pixels(16, 0xAB);
    CHECK(web_renderer::publishFrame(fb, pixels.data(), 2, 2));
    CHECK(fb->frame_counter == 1);
    CHECK(reinterpret_cast<uint8_t*>(fb)[sizeof(WebFrameBuffer)] == 0xAB);
    CHECK(!web_renderer::publishFrame(fb, pixels.data(), 3, 2));  // wrong size -> rejected
    CHECK(fb->frame_counter == 1);
    pthread_mutex_destroy(&fb->mutex);

    std::vector<uint8_t> ring_storage(sizeof(WebFrameBuffer));
    std::memset(ring_storage.data(), 0, ring_storage.size());
    auto* ring = reinterpret_cast<WebFrameBuffer*>(ring_storage.data());
    new (&ring->published_frame) std::atomic<uint64_t>(0);
    new (&ring->published_index) std::atomic<uint32_t>(0);
    new (&ring->consumed_frame) std::atomic<uint64_t>(0);
    ring->buffer_count = kWebDmaBufBuffers;
    pthread_mutex_init(&ring->mutex, nullptr);

    CHECK(web_renderer::acquireDmaBuf(ring, []() { return true; }) == 0);
    web_renderer::publishDmaBuf(ring, 0);
    CHECK(ring->published_frame.load() == 1);
    CHECK(ring->published_index.load() == 0);
    CHECK(web_renderer::acquireDmaBuf(ring, []() { return true; }) == 1);

    web_renderer::publishDmaBuf(ring, 1);
    web_renderer::publishDmaBuf(ring, 2);
    ring->consumed_frame.store(1);
    CHECK(web_renderer::acquireDmaBuf(ring, []() { return true; }) == 0);

    pthread_mutex_destroy(&ring->mutex);

    // The DMA-BUF offer carries fds across the control socket.
    int sockets[2];
    CHECK(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sockets) == 0);
    const int sent_fd = memfd_create("lwe-test", 0);
    CHECK(sent_fd >= 0);
    CHECK(web_renderer::sendDmaBufOffer(sockets[0], &sent_fd, 1));
    int received[4] = {-1, -1, -1, -1};
    CHECK(web_renderer::receiveDmaBufOffer(sockets[1], received, 4) == 1);
    CHECK(received[0] >= 0);
    close(received[0]);
    close(sent_fd);
    close(sockets[0]);
    close(sockets[1]);

    WebTransport transport = WebTransport::Auto;
    CHECK(parseWebTransport("auto", transport) && transport == WebTransport::Auto);
    CHECK(parseWebTransport("dma-buf", transport) && transport == WebTransport::DmaBuf);
    CHECK(parseWebTransport("off-screen", transport) && transport == WebTransport::OffScreen);
    CHECK(parseWebTransport("snapshot", transport) && transport == WebTransport::Snapshot);
    CHECK(!parseWebTransport("widget", transport));
    CHECK(!parseWebTransport("bogus", transport));
    CHECK(strcmp(webTransportName(WebTransport::DmaBuf), "dma-buf") == 0);
    CHECK(strcmp(webTransportName(WebTransport::Auto), "auto") == 0);

    CHECK(web_renderer::entryDirectoryPath("/wallpapers/x/index.html") == "/wallpapers/x/");
    CHECK(web_renderer::entryDirectoryPath("/wallpapers/x/main.html") == "/wallpapers/x/main.html");
    CHECK(web_renderer::entryDirectoryPath("index.html") == "index.html");
    CHECK(web_renderer::entryDirectoryPath("/index.html") == "/");
    CHECK(web_renderer::entryDirectoryPath("/wallpapers/x/index.html5") == "/wallpapers/x/index.html5");

    CHECK(web_renderer::wallpaperRootPath("/wallpapers/x/index.html") == "/wallpapers/x/");
    CHECK(web_renderer::wallpaperRootPath("/wallpapers/x/main.html") == "/wallpapers/x/");
    CHECK(web_renderer::wallpaperRootPath("index.html") == "");
    CHECK(web_renderer::wallpaperRootPath("/index.html") == "/");

    CHECK(web_renderer::entryHttpUrl("/wallpapers/x/index.html", 8080) == "http://127.0.0.1:8080/");
    CHECK(web_renderer::entryHttpUrl("/wallpapers/x/main.html", 8080) == "http://127.0.0.1:8080/main.html");
    CHECK(web_renderer::entryHttpUrl("index.html", 9) == "http://127.0.0.1:9/");
    CHECK(web_renderer::entryHttpUrl("/wallpapers/x/my page.html", 9) == "http://127.0.0.1:9/my%20page.html");

    const auto root_index = web_renderer::resolveServedPath("/wallpapers/x/", "/");
    CHECK(root_index && *root_index == "/wallpapers/x/index.html");
    const auto empty_index = web_renderer::resolveServedPath("/wallpapers/x/", "");
    CHECK(empty_index && *empty_index == "/wallpapers/x/index.html");
    const auto subdir = web_renderer::resolveServedPath("/wallpapers/x/", "/assets/");
    CHECK(subdir && *subdir == "/wallpapers/x/assets/index.html");
    const auto nested = web_renderer::resolveServedPath("/wallpapers/x/", "/images/Logo.svg");
    CHECK(nested && *nested == "/wallpapers/x/images/Logo.svg");
    const auto query = web_renderer::resolveServedPath("/wallpapers/x/", "/main.js?v=1");
    CHECK(query && *query == "/wallpapers/x/main.js");
    const auto encoded = web_renderer::resolveServedPath("/wallpapers/x/", "/my%20file.js");
    CHECK(encoded && *encoded == "/wallpapers/x/my file.js");
    const auto dotdot_inside = web_renderer::resolveServedPath("/wallpapers/x/", "/a/../b.js");
    CHECK(dotdot_inside && *dotdot_inside == "/wallpapers/x/b.js");
    const auto dot_segment = web_renderer::resolveServedPath("/wallpapers/x/", "/./b.js");
    CHECK(dot_segment && *dot_segment == "/wallpapers/x/b.js");
    const auto relative_root = web_renderer::resolveServedPath("", "/b.js");
    CHECK(relative_root && *relative_root == "b.js");
    CHECK(!web_renderer::resolveServedPath("/wallpapers/x/", "/../secret"));
    CHECK(!web_renderer::resolveServedPath("/wallpapers/x/", "/a/../../secret"));
    CHECK(!web_renderer::resolveServedPath("/wallpapers/x/", "/%2e%2e/secret"));
    CHECK(!web_renderer::resolveServedPath("/wallpapers/x/", "/%2E%2E%2fsecret"));
    CHECK(!web_renderer::resolveServedPath("/wallpapers/x/", "/100%zz.js"));
    CHECK(!web_renderer::resolveServedPath("/wallpapers/x/", "/a%00b.js"));

    CHECK(web_renderer::mimeTypeForPath("/w/index.html") == "text/html; charset=utf-8");
    CHECK(web_renderer::mimeTypeForPath("/w/main.JS") == "text/javascript; charset=utf-8");
    CHECK(web_renderer::mimeTypeForPath("/w/mod.mjs") == "text/javascript; charset=utf-8");
    CHECK(web_renderer::mimeTypeForPath("/w/styles.css") == "text/css; charset=utf-8");
    CHECK(web_renderer::mimeTypeForPath("/w/data.json") == "application/json; charset=utf-8");
    CHECK(web_renderer::mimeTypeForPath("/w/app.js.map") == "application/json; charset=utf-8");
    CHECK(web_renderer::mimeTypeForPath("/w/module.wasm") == "application/wasm");
    CHECK(web_renderer::mimeTypeForPath("/w/a.png") == "image/png");
    CHECK(web_renderer::mimeTypeForPath("/w/a.JPG") == "image/jpeg");
    CHECK(web_renderer::mimeTypeForPath("/w/a.jpeg") == "image/jpeg");
    CHECK(web_renderer::mimeTypeForPath("/w/a.gif") == "image/gif");
    CHECK(web_renderer::mimeTypeForPath("/w/a.svg") == "image/svg+xml");
    CHECK(web_renderer::mimeTypeForPath("/w/favicon.ico") == "image/x-icon");
    CHECK(web_renderer::mimeTypeForPath("/w/a.woff") == "font/woff");
    CHECK(web_renderer::mimeTypeForPath("/w/a.woff2") == "font/woff2");
    CHECK(web_renderer::mimeTypeForPath("/w/a.ttf") == "font/ttf");
    CHECK(web_renderer::mimeTypeForPath("/w/a.mp4") == "video/mp4");
    CHECK(web_renderer::mimeTypeForPath("/w/a.webm") == "video/webm");
    CHECK(web_renderer::mimeTypeForPath("/w/notes.txt") == "text/plain; charset=utf-8");
    CHECK(web_renderer::mimeTypeForPath("/w/blob.bin") == "application/octet-stream");
    CHECK(web_renderer::mimeTypeForPath("/w/noext") == "application/octet-stream");

    // Published-but-unpresented frames are RGB-black with alpha set; painted frames are not.
    const uint8_t unpresented[] = {0, 0, 0, 255, 0, 0, 0, 255};
    CHECK(!web_renderer::frameHasVisiblePixels(unpresented, sizeof(unpresented)));
    CHECK(!web_renderer::frameHasVisiblePixels(unpresented, 0));
    CHECK(!web_renderer::frameHasVisiblePixels(nullptr, 0));
    const uint8_t painted[] = {0, 0, 0, 255, 0, 0, 1, 255};
    CHECK(web_renderer::frameHasVisiblePixels(painted, sizeof(painted)));
    const uint8_t blue_only[] = {9, 0, 0, 0};
    CHECK(web_renderer::frameHasVisiblePixels(blue_only, sizeof(blue_only)));

    // Pause and resume decode to their own kinds; shutdown keeps decoding while paused.
    CHECK(WEB_INPUT_PAUSE == 8 && WEB_INPUT_RESUME == 9);
    WebInputMessage pause_msg = {};
    pause_msg.type = WEB_INPUT_PAUSE;
    CHECK(web_renderer::decodeInput(pause_msg).kind == web_renderer::EventKind::Pause);
    WebInputMessage resume_msg = {};
    resume_msg.type = WEB_INPUT_RESUME;
    CHECK(web_renderer::decodeInput(resume_msg).kind == web_renderer::EventKind::Resume);

    // A repeated pause or resume changes nothing.
    web_renderer::PauseState pause_state;
    CHECK(!pause_state.paused());
    CHECK(!pause_state.set(false));
    CHECK(pause_state.set(true) && pause_state.paused());
    CHECK(!pause_state.set(true) && pause_state.paused());
    CHECK(pause_state.set(false) && !pause_state.paused());
    CHECK(!pause_state.set(false) && !pause_state.paused());

    // Every slot in flight: the wait ends with -1 once keep_waiting says stop, so a pause cannot hang it.
    std::vector<uint8_t> full_storage(sizeof(WebFrameBuffer));
    std::memset(full_storage.data(), 0, full_storage.size());
    auto* full = reinterpret_cast<WebFrameBuffer*>(full_storage.data());
    new (&full->published_frame) std::atomic<uint64_t>(kWebDmaBufBuffers);
    new (&full->consumed_frame) std::atomic<uint64_t>(0);
    full->buffer_count = kWebDmaBufBuffers;
    int spins = 0;
    CHECK(web_renderer::acquireDmaBuf(full, [&spins]() { return ++spins < 3; }) == -1);
    CHECK(spins == 3);

    // A free slot is returned without asking keep_waiting.
    bool asked = false;
    full->consumed_frame.store(1);
    CHECK(web_renderer::acquireDmaBuf(full, [&asked]() {
              asked = true;
              return false;
          }) == 0);
    CHECK(!asked);

    return test::finish("web renderer shared checks");
}
