#ifndef SHARED_AUDIO_AUDIO_ENGINE_INTERNAL_H
#define SHARED_AUDIO_AUDIO_ENGINE_INTERNAL_H

#include <stdint.h>
#include <string.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include "audio_engine.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include <miniaudio.h>
#pragma GCC diagnostic pop

namespace audio_engine_internal {
constexpr uint32_t kFftSize = 1024;
constexpr uint32_t kBandCount = 64;

// Reduce one channel of `kFftSize` samples into `kBandCount` log-spaced linear peak magnitudes.
void computeBands(const float* samples, uint32_t sample_rate, float* out_bands);

// Advance one channel's bands by `dt` seconds (1/60 s when dt <= 0): `band_power` is the averaged
// power of each band and `smoothed` the displayed level, both kept between frames.
void smoothBands(const float* peaks, float dt, float* band_power, float* smoothed);
}  // namespace audio_engine_internal

using audio_engine_internal::kBandCount;
using audio_engine_internal::kFftSize;

struct AudioEngine::Impl {
    ma_engine engine = {};
    bool engine_ok = false;
    bool disabled = false;
    float master_volume = 1.0f;

    struct GroupState {
        float volume = 1.0f;
        bool fading = false;
    };
    std::vector<GroupState> groups = {GroupState{}};  // index 0 == kDefaultGroup
    std::vector<GroupId> group_free;

    struct SoundSlot {
        ma_sound sound = {};
        ma_decoder decoder = {};
        bool has_decoder = false;
        // Ogg Vorbis is decoded up front (see ogg_decoder.h); the buffer plays from this PCM.
        std::vector<int16_t> vorbis_pcm;
        ma_audio_buffer vorbis_buffer = {};
        bool has_vorbis_buffer = false;
        bool active = false;
        GroupId group = kDefaultGroup;
        float base_volume = 1.0f;

        void shutdown() {
            if (!active) return;
            ma_sound_uninit(&sound);
            if (has_decoder) ma_decoder_uninit(&decoder);
            has_decoder = false;
            if (has_vorbis_buffer) ma_audio_buffer_uninit(&vorbis_buffer);
            has_vorbis_buffer = false;
            vorbis_pcm.clear();
            active = false;
        }
    };
    std::vector<std::unique_ptr<SoundSlot>> sound_slots;
    std::vector<SoundHandle> sound_free;

    struct Stream {
        ma_data_source_base base = {};
        ma_pcm_rb rb = {};
        ma_sound sound = {};
        uint32_t channels = 2;
        uint32_t sample_rate = 48000;
        float volume = 1.0f;
        bool muted = false;
        bool sound_ready = false;
        bool rb_ready = false;
        GroupId group = kDefaultGroup;
        std::atomic<uint32_t> underruns{0};
        std::atomic<uint64_t> dropped_frames{0};
    };
    // Guards the streams table, which video feeder threads push to while the main thread creates streams.
    std::mutex stream_mutex;
    std::vector<std::unique_ptr<Stream>> streams;
    std::vector<StreamHandle> stream_free;

    // Owns device enumeration; playback and capture devices are created from it.
    ma_context context = {};
    bool context_ok = false;

    // Name substring from --audio-device; empty or "default" means the system default device.
    std::string device_name;
    ma_device_id playback_id = {};
    bool has_playback_id = false;

    bool capture_wanted = true;
    ma_device capture_device = {};
    bool capture_ok = false;
    uint32_t capture_rate = 48000;
    uint32_t capture_channels = 2;

    std::mutex capture_mutex;
    float window_left[kFftSize] = {};
    float window_right[kFftSize] = {};
    float pending_left[kBandCount] = {};
    float pending_right[kBandCount] = {};
    bool pending_valid = false;
    float band_power_left[kBandCount] = {};
    float band_power_right[kBandCount] = {};

    Spectrum spectrum;
    bool capture_logged_signal = false;

    static ma_result streamRead(ma_data_source* data_source, void* frames_out, ma_uint64 frame_count,
                                ma_uint64* frames_read) {
        auto* stream = reinterpret_cast<Stream*>(data_source);
        auto* out = static_cast<uint8_t*>(frames_out);
        const size_t frame_bytes = (size_t)stream->channels * sizeof(float);
        ma_uint64 total = 0;
        while (total < frame_count) {
            ma_uint32 available = ma_pcm_rb_available_read(&stream->rb);
            if (available == 0) break;
            void* read_ptr = nullptr;
            ma_uint32 to_read = (ma_uint32)std::min<ma_uint64>(available, frame_count - total);
            if (ma_pcm_rb_acquire_read(&stream->rb, &to_read, &read_ptr) != MA_SUCCESS || to_read == 0) break;
            memcpy(out + total * frame_bytes, read_ptr, (size_t)to_read * frame_bytes);
            ma_pcm_rb_commit_read(&stream->rb, to_read);
            total += to_read;
        }
        if (total < frame_count) {
            memset(out + total * frame_bytes, 0, (size_t)(frame_count - total) * frame_bytes);
            stream->underruns.fetch_add(1, std::memory_order_relaxed);
        }
        *frames_read = frame_count;
        return MA_SUCCESS;
    }

    static ma_result streamSeek(ma_data_source*, ma_uint64) {
        return MA_NOT_IMPLEMENTED;
    }

    static ma_result streamGetFormat(ma_data_source* data_source, ma_format* format, ma_uint32* channels,
                                     ma_uint32* sample_rate, ma_channel*, size_t) {
        auto* stream = reinterpret_cast<Stream*>(data_source);
        if (format) *format = ma_format_f32;
        if (channels) *channels = stream->channels;
        if (sample_rate) *sample_rate = stream->sample_rate;
        return MA_SUCCESS;
    }

    static ma_result streamGetCursor(ma_data_source*, ma_uint64* cursor) {
        if (cursor) *cursor = 0;
        return MA_NOT_IMPLEMENTED;
    }

    static ma_result streamGetLength(ma_data_source*, ma_uint64* length) {
        if (length) *length = 0;
        return MA_NOT_IMPLEMENTED;
    }

    static ma_data_source_vtable streamVtable;
    static void captureCallback(ma_device* device, void*, const void* input, ma_uint32 frame_count);
};

#endif  // SHARED_AUDIO_AUDIO_ENGINE_INTERNAL_H
