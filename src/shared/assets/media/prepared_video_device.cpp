#include "prepared_video_device.h"

#include <future>
#include <mutex>
#include <utility>

#include "shared/core/logger.h"

extern "C" {
#include <libavutil/hwcontext.h>
}

namespace {
struct PreparedDevice {
    std::mutex mutex;
    std::string drm_node;
    std::future<AVBufferRef*> device;
};

PreparedDevice& prepared() {
    static PreparedDevice instance;
    return instance;
}

AVBufferRef* openVideoDevice(const std::string& drm_node) {
    AVBufferRef* device = nullptr;
    if (av_hwdevice_ctx_create(&device, AV_HWDEVICE_TYPE_VAAPI, drm_node.c_str(), nullptr, 0) < 0) return nullptr;
    LOG_TAG_D("DECODER", "Opened the video driver early on %s", drm_node.c_str());
    return device;
}
}  // namespace

void prepareVideoDevice(const std::string& drm_node, std::function<bool()> is_needed) {
    if (drm_node.empty()) return;
    PreparedDevice& state = prepared();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (state.device.valid()) return;
    state.drm_node = drm_node;
    state.device = std::async(std::launch::async, [drm_node, is_needed = std::move(is_needed)] {
        return is_needed() ? openVideoDevice(drm_node) : nullptr;
    });
}

AVBufferRef* takePreparedVideoDevice(const std::string& drm_node) {
    PreparedDevice& state = prepared();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.device.valid() || state.drm_node != drm_node) return nullptr;
    return state.device.get();
}

void releasePreparedVideoDevice() {
    PreparedDevice& state = prepared();
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.device.valid()) return;
    AVBufferRef* device = state.device.get();
    av_buffer_unref(&device);
}
