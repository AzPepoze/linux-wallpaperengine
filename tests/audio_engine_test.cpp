#include "shared/audio/audio_engine.h"

#include <math.h>

#include <algorithm>
#include <atomic>

#include <string>
#include <vector>

#include "shared/audio/audio_engine_internal.h"
#include "test_util.h"

namespace {
constexpr float kFrameSeconds = 1.0f / 60.0f;
constexpr float kReleaseSeconds = 0.14f;

// Peak 256 is a full-scale band: its displayed level settles near 0.8.
void testSpectrumRiseIsEased() {
    using audio_engine_internal::kBandCount;
    const std::vector<float> loud(kBandCount, 256.0f);
    std::vector<float> power(kBandCount, 0.0f);
    std::vector<float> level(kBandCount, 0.0f);

    audio_engine_internal::smoothBands(loud.data(), kFrameSeconds, power.data(), level.data());
    const float after_one_frame = level[0];
    for (int frame = 1; frame < 30; ++frame) {
        audio_engine_internal::smoothBands(loud.data(), kFrameSeconds, power.data(), level.data());
    }
    const float after_half_second = level[0];
    CHECK(after_one_frame < 0.9f * after_half_second);
    CHECK(after_half_second > 0.79f);
}

// A drop to silence never falls faster than the release time constant.
void testSpectrumFallFollowsRelease() {
    using audio_engine_internal::kBandCount;
    const std::vector<float> loud(kBandCount, 256.0f);
    const std::vector<float> silence(kBandCount, 0.0f);
    std::vector<float> power(kBandCount, 0.0f);
    std::vector<float> level(kBandCount, 0.0f);
    for (int frame = 0; frame < 60; ++frame) {
        audio_engine_internal::smoothBands(loud.data(), kFrameSeconds, power.data(), level.data());
    }
    const float peak_level = level[0];

    const int frames = 6;
    for (int frame = 0; frame < frames; ++frame) {
        audio_engine_internal::smoothBands(silence.data(), kFrameSeconds, power.data(), level.data());
    }
    const float expected_floor = peak_level * expf(-frames * kFrameSeconds / kReleaseSeconds);
    CHECK(level[0] >= expected_floor - 1e-4f);
}

// A named output is picked when present, the system default otherwise, and again once it returns.
void testPreferredOutputSelection() {
    using audio_engine_internal::findPreferredOutput;
    const std::vector<std::string> outputs = {"Built-in Audio", "USB Headset"};
    CHECK(findPreferredOutput("usb", outputs) == 1);
    CHECK(findPreferredOutput("USB HEADSET", outputs) == 1);

    const std::vector<std::string> unplugged = {"Built-in Audio"};
    CHECK(findPreferredOutput("usb", unplugged) == -1);

    const std::vector<std::string> back_again = {"Built-in Audio", "Monitor Sink", "USB Headset"};
    CHECK(findPreferredOutput("usb", back_again) == 2);

    CHECK(findPreferredOutput("", outputs) == -1);
    CHECK(findPreferredOutput("default", outputs) == -1);
}
// Offline engine: no device, so the test pulls the same read the device callback uses.
class OfflineSound {
   public:
    OfflineSound() {
        ma_engine_config config = ma_engine_config_init();
        config.noDevice = MA_TRUE;
        config.channels = kChannels;
        config.sampleRate = kSampleRate;
        ready_ = ma_engine_init(&config, &engine_) == MA_SUCCESS;
        if (!ready_) return;
        const ma_waveform_config wave = ma_waveform_config_init(ma_format_f32, kChannels, kSampleRate,
                                                                ma_waveform_type_sine, 0.5, 440.0);
        ma_waveform_init(&wave, &waveform_);
        ready_ = ma_sound_init_from_data_source(&engine_, &waveform_, 0, nullptr, &sound_) == MA_SUCCESS;
        if (ready_) ma_sound_start(&sound_);
    }

    ~OfflineSound() {
        if (ready_) ma_sound_uninit(&sound_);
        ma_waveform_uninit(&waveform_);
        ma_engine_uninit(&engine_);
    }

    bool ready() const {
        return ready_;
    }

    // Reads one device buffer of kCallbackFrames and returns its samples.
    std::vector<float> callback() {
        std::vector<float> output(kCallbackFrames * kChannels, 1.0f);
        audio_engine_internal::readPlayback(&engine_, paused_, output.data(), kCallbackFrames, ma_format_f32,
                                            kChannels);
        return output;
    }

    void setPaused(bool paused) {
        paused_.store(paused);
    }

    uint64_t cursor() {
        ma_uint64 frames = 0;
        ma_sound_get_cursor_in_pcm_frames(&sound_, &frames);
        return frames;
    }

   private:
    static constexpr ma_uint32 kChannels = 2;
    static constexpr ma_uint32 kSampleRate = 48000;
    static constexpr ma_uint32 kCallbackFrames = 256;

    ma_engine engine_ = {};
    ma_waveform waveform_ = {};
    ma_sound sound_ = {};
    std::atomic<bool> paused_{false};
    bool ready_ = false;
};

bool allZero(const std::vector<float>& samples) {
    return std::all_of(samples.begin(), samples.end(), [](float v) { return v == 0.0f; });
}

constexpr int kResumeBuffers = 4;

// A paused callback writes silence, counts as a callback, and leaves the sound where it was.
void testPausedCallbackKeepsSoundPosition() {
    OfflineSound offline;
    CHECK(offline.ready());
    if (!offline.ready()) return;

    CHECK(!allZero(offline.callback()));
    const uint64_t before_pause = offline.cursor();
    CHECK(before_pause > 0);

    offline.setPaused(true);
    CHECK(allZero(offline.callback()));
    CHECK(allZero(offline.callback()));
    CHECK(offline.cursor() == before_pause);

    offline.setPaused(false);
    CHECK(!allZero(offline.callback()));
    // The reported cursor trails the mixed output by about one buffer, so allow a few buffers to show progress.
    for (int buffer = 0; buffer < kResumeBuffers && offline.cursor() <= before_pause; ++buffer) offline.callback();
    CHECK(offline.cursor() > before_pause);
}
}  // namespace

int main() {
    testPausedCallbackKeepsSoundPosition();
    testSpectrumRiseIsEased();
    testSpectrumFallFollowsRelease();
    testPreferredOutputSelection();

    AudioEngine& audio = AudioEngine::instance();

    CHECK(audio.groupVolume(AudioEngine::kDefaultGroup) == 1.0f);

    const AudioEngine::GroupId g1 = audio.createGroup();
    const AudioEngine::GroupId g2 = audio.createGroup();
    CHECK(g1 != AudioEngine::kDefaultGroup);
    CHECK(g2 != AudioEngine::kDefaultGroup);
    CHECK(g1 != g2);

    audio.setGroupVolume(g1, 0.25f);
    CHECK(audio.groupVolume(g1) == 0.25f);
    CHECK(audio.groupVolume(g2) == 1.0f);

    CHECK(!audio.groupFading(g1));
    audio.beginGroupFade(g1);
    CHECK(audio.groupFading(g1));
    audio.cancelGroupFade(g1);
    CHECK(!audio.groupFading(g1));

    audio.destroyGroup(g1);
    audio.destroyGroup(AudioEngine::kDefaultGroup);
    CHECK(audio.groupVolume(AudioEngine::kDefaultGroup) == 1.0f);

    const AudioEngine::StreamHandle stream = audio.createStream(48000, 2);
    CHECK(stream != AudioEngine::kInvalidStream);
    const std::vector<float> frames((25000 + 1024) * 2, 0.0f);
    audio.pushStream(stream, frames.data(), (uint32_t)(frames.size() / 2));
    CHECK(audio.streamDroppedFrames(stream) == 0);
    CHECK(audio.streamQueuedFrames(stream) >= 24000);
    audio.destroyStream(stream);

    audio.setCaptureEnabled(false);
    CHECK(!audio.hasCapture());
    audio.update(1.0f / 60.0f);
    CHECK(audio.spectrum().bands64_left[0] == 0.0f);
    audio.setCaptureEnabled(false);
    CHECK(!audio.hasCapture());

    return test::finish("audio engine group checks");
}
