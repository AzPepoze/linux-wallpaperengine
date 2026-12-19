// Out-of-process QtWebEngine renderer; publishes BGRA frames into engine-owned shared memory.

#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>

#include <QApplication>
#include <QUrl>
#include <memory>
#include <string>

#include "wallpaper/web/web_ipc.h"
#include "wallpaper/web/web_local_server.h"
#include "wallpaper/web/web_render_control.h"
#include "wallpaper/web/web_renderer_shared.h"
#include "wallpaper/web/web_transport.h"
#include "wallpaper/web/web_vulkan_backend.h"
#include "wallpaper/web/web_widget_backend.h"

namespace {

const char* argValue(int argc, char** argv, const char* name, const char* fallback) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (strcmp(argv[i], name) == 0) return argv[i + 1];
    }
    return fallback;
}

// The offscreen QPA plugin lacks a session platform for render-control, so it runs the widget backend.
bool hasSessionDisplay() {
    const char* wayland = getenv("WAYLAND_DISPLAY");
    const char* x11 = getenv("DISPLAY");
    return (wayland && wayland[0]) || (x11 && x11[0]);
}

}  // namespace

int main(int argc, char** argv) {
    // The startup check: reaching here means the Qt libraries loaded, before any Qt object exists.
    if (argc > 1 && strcmp(argv[1], web_renderer::kProbeArgument) == 0) return 0;
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    const bool has_display = hasSessionDisplay();
    if (!has_display) setenv("QT_QPA_PLATFORM", "offscreen", 1);
    setenv("QTWEBENGINE_DISABLE_SANDBOX", "1", 0);
    if (!getenv("QTWEBENGINE_CHROMIUM_FLAGS")) {
        setenv("QTWEBENGINE_CHROMIUM_FLAGS",
               "--no-sandbox --disable-dev-shm-usage --ignore-gpu-blocklist --enable-gpu-rasterization "
               "--use-gl=angle --use-angle=gl",
               1);
    }
    // Must be set before QApplication.
    const char* devtools_port = argValue(argc, argv, "--devtools", nullptr);
    if (devtools_port && devtools_port[0]) setenv("QTWEBENGINE_REMOTE_DEBUGGING", devtools_port, 1);

    const char* html = argValue(argc, argv, "--html", nullptr);
    const char* properties = argValue(argc, argv, "--properties", "{}");
    const int memfd = atoi(argValue(argc, argv, "--memfd", "-1"));
    const int ctrl_fd = atoi(argValue(argc, argv, "--ctrl", "-1"));
    const uint32_t width = static_cast<uint32_t>(atoi(argValue(argc, argv, "--width", "1280")));
    const uint32_t height = static_cast<uint32_t>(atoi(argValue(argc, argv, "--height", "720")));
    const uint32_t fps = static_cast<uint32_t>(atoi(argValue(argc, argv, "--fps", "60")));
    if (!html || memfd < 0 || width == 0 || height == 0) {
        fprintf(stderr, "web renderer: missing arguments\n");
        return 2;
    }

    const size_t size = sizeof(WebFrameBuffer) + static_cast<size_t>(width) * height * 4;
    void* mapping = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, 0);
    if (mapping == MAP_FAILED) {
        fprintf(stderr, "web renderer: mmap failed\n");
        return 3;
    }
    auto* frame = reinterpret_cast<WebFrameBuffer*>(mapping);
    frame->width = width;
    frame->height = height;
    frame->pixel_format = 1;

    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QtWebEngineQuick::initialize();
    QApplication app(argc, argv);

    // Serve the wallpaper directory over loopback http so History.replaceState works on one http
    // origin (it is denied on a file origin); fall back to the file URL when listening fails.
    web_renderer::LocalFileServer local_server(web_renderer::wallpaperRootPath(html));
    std::string entry_url;
    if (local_server.start()) {
        entry_url = web_renderer::entryHttpUrl(html, local_server.port());
        fprintf(stderr, "web renderer: serving wallpaper at %s\n", entry_url.c_str());
    } else {
        entry_url = QUrl::fromLocalFile(QString::fromStdString(web_renderer::entryDirectoryPath(html)))
                        .toString()
                        .toStdString();
        fprintf(stderr, "web renderer: WARN loopback server unavailable (%s), falling back to file URL\n",
                local_server.errorString().toUtf8().constData());
    }

    const char* transport_arg = argValue(argc, argv, "--transport", "auto");
    WebTransport transport;
    if (!parseWebTransport(transport_arg, transport)) {
        fprintf(stderr, "web renderer: invalid transport '%s'\n", transport_arg);
        return 5;
    }

    std::unique_ptr<web_renderer::FrameRenderer> renderer;
    auto try_dmabuf = [&]() {
        if (!has_display) return;
        auto candidate = std::make_unique<web_renderer::VulkanBackend>(frame, width, height, fps);
        if (candidate->start(entry_url, properties, ctrl_fd)) {
            fprintf(stderr, "web renderer: using DMA-BUF backend\n");
            renderer = std::move(candidate);
        } else if (transport == WebTransport::Auto) {
            fprintf(stderr, "web renderer: DMA-BUF backend unavailable, falling back\n");
        }
    };
    auto try_offscreen = [&]() {
        if (!has_display) return;
        auto candidate = std::make_unique<web_renderer::RenderControlBackend>(frame, width, height, fps);
        if (candidate->start(entry_url, properties, ctrl_fd)) {
            fprintf(stderr, "web renderer: using offscreen render-control backend\n");
            renderer = std::move(candidate);
        } else if (transport == WebTransport::Auto) {
            fprintf(stderr, "web renderer: render-control backend unavailable, falling back\n");
        }
    };
    auto try_snapshot = [&]() {
        auto candidate = std::make_unique<web_renderer::WidgetBackend>(frame, width, height, fps);
        if (candidate->start(entry_url, properties, ctrl_fd)) {
            fprintf(stderr, "web renderer: using widget backend\n");
            renderer = std::move(candidate);
        }
    };

    switch (transport) {
        case WebTransport::DmaBuf:
            try_dmabuf();
            break;
        case WebTransport::OffScreen:
            try_offscreen();
            break;
        case WebTransport::Snapshot:
            try_snapshot();
            break;
        case WebTransport::Auto:
            try_dmabuf();
            if (!renderer) try_offscreen();
            if (!renderer) try_snapshot();
            break;
    }
    if (!renderer) {
        fprintf(stderr, "web renderer: transport '%s' unavailable\n", transport_arg);
        return 4;
    }
    return app.exec();
}
