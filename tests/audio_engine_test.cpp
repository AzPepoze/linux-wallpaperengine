#include "shared/audio/audio_engine.h"

#include <math.h>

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
}  // namespace

int main() {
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
