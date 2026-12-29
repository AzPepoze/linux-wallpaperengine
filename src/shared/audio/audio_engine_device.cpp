#include <ctype.h>
#include <string.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "audio_engine_internal.h"
#include "shared/core/logger.h"
#include "shared/core/user_message.h"

namespace {
constexpr std::chrono::milliseconds kWatchPollInterval{1000};
// A device whose callback counter has not moved for this many polls is reopened.
constexpr uint32_t kStalledPollLimit = 3;

bool nameContains(const char* name, const char* needle) {
    if (!name || !needle) return false;
    const size_t needle_len = strlen(needle);
    if (needle_len == 0) return false;
    for (const char* p = name; *p; ++p) {
        size_t i = 0;
        while (i < needle_len && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) ++i;
        if (i == needle_len) return true;
    }
    return false;
}

// ma_device_uninit() alone never wakes the PulseAudio loop of a stream whose device is gone; stopping does.
void stopAndUninit(ma_device& device) {
    ma_device_stop(&device);
    ma_device_uninit(&device);
}

bool isDefaultDevice(const std::string& name) {
    return name.empty() || name == "default";
}

// Counts polls without callbacks; true once the device has been silent for kStalledPollLimit polls.
bool countStall(uint64_t callbacks, uint64_t& seen, uint32_t& stalls) {
    if (callbacks != seen) {
        seen = callbacks;
        stalls = 0;
        return false;
    }
    ++stalls;
    return stalls >= kStalledPollLimit;
}

// PulseAudio names the monitor of a sink "<sink>.monitor"; match it exactly.
const ma_device_info* findPulseMonitor(const audio_engine_internal::OutputSink& sink,
                                       const ma_device_info* captures, ma_uint32 count) {
    if (!sink.valid) return nullptr;
    const std::string wanted = std::string(sink.id.pulse) + ".monitor";
    for (ma_uint32 i = 0; i < count; ++i) {
        if (wanted == captures[i].id.pulse) return &captures[i];
    }
    return nullptr;
}

// Other backends: the first monitor, preferring one whose name contains the output's name.
const ma_device_info* findNamedMonitor(ma_context& context, const audio_engine_internal::OutputSink& sink,
                                       const ma_device_info* captures, ma_uint32 count) {
    ma_device_info output = {};
    const ma_device_id* output_id = sink.valid ? &sink.id : nullptr;
    const bool has_output =
        ma_context_get_device_info(&context, ma_device_type_playback, output_id, &output) == MA_SUCCESS;
    const ma_device_info* monitor = nullptr;
    for (ma_uint32 i = 0; i < count; ++i) {
        if (!nameContains(captures[i].name, "monitor")) continue;
        if (monitor == nullptr) monitor = &captures[i];
        if (has_output && nameContains(captures[i].name, output.name)) return &captures[i];
    }
    return monitor;
}

const ma_device_info* findMonitor(ma_context& context, const audio_engine_internal::OutputSink& sink,
                                  const ma_device_info* captures, ma_uint32 count) {
    if (context.backend == ma_backend_pulseaudio) return findPulseMonitor(sink, captures, count);
    return findNamedMonitor(context, sink, captures, count);
}
}  // namespace

namespace audio_engine_internal {
bool sameOutput(const OutputSink& a, const OutputSink& b) {
    if (a.pinned != b.pinned || a.valid != b.valid) return false;
    return !a.valid || ma_device_id_equal(&a.id, &b.id);
}

int findPreferredOutput(const std::string& preferred, const std::vector<std::string>& names) {
    if (isDefaultDevice(preferred)) return -1;
    for (size_t i = 0; i < names.size(); ++i) {
        if (nameContains(names[i].c_str(), preferred.c_str())) return (int)i;
    }
    return -1;
}
}  // namespace audio_engine_internal

using audio_engine_internal::OutputSink;

// ============================
// Helpers
// ============================

bool AudioEngine::ensureContext() {
    if (impl->context_ok) return true;
    if (ma_context_init(nullptr, 0, nullptr, &impl->context) != MA_SUCCESS) return false;
    impl->context_ok = true;
    return true;
}

void AudioEngine::reportPreferredState(bool found) {
    const bool missing = !isDefaultDevice(impl->device_name) && !found;
    if (missing == impl->preferred_missing) return;
    impl->preferred_missing = missing;
    if (missing) {
        LOG_TAG_W("AUDIO", "%s",
                  userMessage("Output '" + impl->device_name + "' is missing; using the system output until it returns.",
                              "Pass a device name from --list-audio-devices to --audio-device.", {}, "", {})
                      .c_str());
    } else if (!isDefaultDevice(impl->device_name)) {
        LOG_TAG_I("AUDIO", "Output '%s' is back; playing on it again", impl->device_name.c_str());
    }
}

void AudioEngine::noteCaptureFailure(const std::string& reason) {
    if (impl->capture_failed) return;
    impl->capture_failed = true;
    LOG_TAG_W("AUDIO", "%s; audio spectrum stays at zero", reason.c_str());
}

void AudioEngine::notePlaybackFailure() {
    impl->playback_ok = false;
    if (impl->playback_failed) return;
    impl->playback_failed = true;
    LOG_TAG_W("AUDIO", "%s",
              userMessage("No playback device available; file and video audio will be silent.",
                          "Run with --no-audio to skip audio.", {}, "", {})
                  .c_str());
}

// ============================
// Target selection
// ============================

// Picks the pinned device when the preferred one is present, else the system output.
void AudioEngine::resolveSink() {
    impl->wanted_sink = OutputSink{};
    ma_device_info* playback_devices = nullptr;
    ma_uint32 playback_count = 0;
    ma_device_info* capture_devices = nullptr;
    ma_uint32 capture_count = 0;
    ma_context_get_devices(&impl->context, &playback_devices, &playback_count, &capture_devices, &capture_count);

    std::vector<std::string> names;
    names.reserve(playback_count);
    for (ma_uint32 i = 0; i < playback_count; ++i) names.push_back(playback_devices[i].name);
    const int index = audio_engine_internal::findPreferredOutput(impl->device_name, names);
    reportPreferredState(index >= 0);

    if (index >= 0) {
        impl->wanted_sink.id = playback_devices[index].id;
        impl->wanted_sink.pinned = true;
        impl->wanted_sink.valid = true;
        return;
    }
    ma_device_info system_output = {};
    if (ma_context_get_device_info(&impl->context, ma_device_type_playback, nullptr, &system_output) == MA_SUCCESS) {
        impl->wanted_sink.id = system_output.id;
        impl->wanted_sink.valid = true;
    }
}

// ============================
// Playback device
// ============================

void AudioEngine::openPlayback() {
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = audio_engine_internal::kOutputChannels;
    config.playback.pDeviceID = impl->wanted_sink.pinned ? &impl->wanted_sink.id : nullptr;
    config.sampleRate = audio_engine_internal::kOutputSampleRate;
    config.dataCallback = Impl::playbackCallback;
    config.pUserData = impl.get();

    impl->playback_sink = impl->wanted_sink;
    impl->playback_seen = impl->playback_callbacks.load();
    impl->playback_stalls = 0;
    if (ma_device_init(&impl->context, &config, &impl->playback_device) != MA_SUCCESS) {
        notePlaybackFailure();
        return;
    }
    if (ma_device_start(&impl->playback_device) != MA_SUCCESS) {
        ma_device_uninit(&impl->playback_device);
        notePlaybackFailure();
        return;
    }
    impl->playback_ok = true;
    impl->playback_failed = false;
    LOG_TAG_I("AUDIO", "Playback device opened (%u Hz, %u channels)", impl->playback_device.sampleRate,
              impl->playback_device.playback.channels);
}

void AudioEngine::closePlayback() {
    if (!impl->playback_ok) return;
    stopAndUninit(impl->playback_device);
    impl->playback_ok = false;
}

void AudioEngine::syncPlayback() {
    if (impl->playback_ok && audio_engine_internal::sameOutput(impl->wanted_sink, impl->playback_sink)) return;
    closePlayback();
    openPlayback();
}

// ============================
// Capture device
// ============================

void AudioEngine::openCapture() {
    ma_device_info* playback_devices = nullptr;
    ma_uint32 playback_count = 0;
    ma_device_info* capture_devices = nullptr;
    ma_uint32 capture_count = 0;
    ma_context_get_devices(&impl->context, &playback_devices, &playback_count, &capture_devices, &capture_count);

    const ma_device_info* monitor = findMonitor(impl->context, impl->wanted_sink, capture_devices, capture_count);
    if (!monitor) {
        noteCaptureFailure("No output monitor found");
        return;
    }

    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_f32;
    config.capture.channels = audio_engine_internal::kOutputChannels;
    config.capture.pDeviceID = &monitor->id;
    config.sampleRate = audio_engine_internal::kOutputSampleRate;
    config.dataCallback = Impl::captureCallback;
    config.pUserData = impl.get();

    if (ma_device_init(&impl->context, &config, &impl->capture_device) != MA_SUCCESS) {
        noteCaptureFailure("Failed to open monitor capture");
        return;
    }
    impl->capture_rate = impl->capture_device.sampleRate;
    impl->capture_channels = impl->capture_device.capture.channels;
    if (ma_device_start(&impl->capture_device) != MA_SUCCESS) {
        ma_device_uninit(&impl->capture_device);
        noteCaptureFailure("Failed to start monitor capture");
        return;
    }

    impl->capture_sink = impl->wanted_sink;
    impl->capture_seen = impl->capture_callbacks.load();
    impl->capture_stalls = 0;
    {
        std::lock_guard<std::mutex> lock(impl->capture_mutex);
        impl->capture_logged_signal = false;
    }
    impl->capture_ok = true;
    impl->capture_failed = false;
    LOG_TAG_I("AUDIO", "Capture device opened on '%s' (%u Hz, %u channels, spectrum enabled)", monitor->name,
              impl->capture_rate, impl->capture_channels);
}

void AudioEngine::closeCapture() {
    if (impl->capture_ok) {
        stopAndUninit(impl->capture_device);
        impl->capture_ok = false;
    }
    std::lock_guard<std::mutex> lock(impl->capture_mutex);
    impl->pending_valid = false;
    impl->spectrum_stale = true;
}

void AudioEngine::syncCapture() {
    if (impl->capture_ok && audio_engine_internal::sameOutput(impl->wanted_sink, impl->capture_sink)) return;
    closeCapture();
    openCapture();
}

// ============================
// Reconcile and watcher
// ============================

// Brings both devices in line with the preference and the current outputs. device_mutex must be held.
void AudioEngine::reconcileDevices() {
    if (!impl->engine_ok) return;
    resolveSink();
    syncPlayback();
    if (impl->capture_wanted) syncCapture();
}

// Without a server at startup miniaudio settles on ALSA or its null backend and never leaves it.
void AudioEngine::connectToServer() {
    if (!impl->context_ok || impl->context.backend == ma_backend_pulseaudio) return;
    const ma_backend server = ma_backend_pulseaudio;
    ma_context probe = {};
    if (ma_context_init(&server, 1, nullptr, &probe) != MA_SUCCESS) return;
    ma_context_uninit(&probe);

    closeCapture();
    closePlayback();
    ma_context_uninit(&impl->context);
    impl->context_ok = ma_context_init(&server, 1, nullptr, &impl->context) == MA_SUCCESS;
    if (impl->context_ok) LOG_TAG_I("AUDIO", "Audio server is up; switching to it");
}

// One watcher pass: reopens silent devices, then follows any change of target. device_mutex is taken here.
void AudioEngine::pollDevices() {
    std::lock_guard<std::mutex> lock(impl->device_mutex);
    connectToServer();
    if (!ensureContext()) return;
    if (impl->playback_ok &&
        countStall(impl->playback_callbacks.load(), impl->playback_seen, impl->playback_stalls)) {
        LOG_TAG_I("AUDIO", "Playback device stopped responding; reopening it");
        closePlayback();
    }
    if (impl->capture_ok &&
        countStall(impl->capture_callbacks.load(), impl->capture_seen, impl->capture_stalls)) {
        LOG_TAG_I("AUDIO", "Capture device stopped responding; reopening it");
        closeCapture();
    }
    reconcileDevices();
}

void AudioEngine::watchDevices() {
    std::unique_lock<std::mutex> wait_lock(impl->watch_mutex);
    while (!impl->watch_wakeup.wait_for(wait_lock, kWatchPollInterval, [this] { return impl->watch_stop; })) {
        wait_lock.unlock();
        pollDevices();
        wait_lock.lock();
    }
}

void AudioEngine::startWatcher() {
    if (impl->watcher.joinable()) return;
    {
        std::lock_guard<std::mutex> lock(impl->watch_mutex);
        impl->watch_stop = false;
    }
    impl->watcher = std::thread([this] { watchDevices(); });
}

void AudioEngine::stopWatcher() {
    {
        std::lock_guard<std::mutex> lock(impl->watch_mutex);
        impl->watch_stop = true;
    }
    impl->watch_wakeup.notify_all();
    if (impl->watcher.joinable()) impl->watcher.join();
}

// ============================
// Audio thread callbacks
// ============================

void audio_engine_internal::readPlayback(ma_engine* engine, const std::atomic<bool>& paused, void* output,
                                         ma_uint32 frame_count, ma_format format, ma_uint32 channels) {
    if (paused.load(std::memory_order_relaxed)) {
        ma_silence_pcm_frames(output, frame_count, format, channels);
        return;
    }
    ma_engine_read_pcm_frames(engine, output, frame_count, nullptr);
}

void AudioEngine::Impl::playbackCallback(ma_device* device, void* output, const void*, ma_uint32 frame_count) {
    auto* impl = static_cast<Impl*>(device->pUserData);
    audio_engine_internal::readPlayback(&impl->engine, impl->paused, output, frame_count, device->playback.format,
                                        device->playback.channels);
    impl->playback_callbacks.fetch_add(1, std::memory_order_relaxed);
}
