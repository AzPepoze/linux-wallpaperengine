#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>

namespace wallpaper_engine {

// Where an MP4 starts in the first bytes of a file, or -1. A TEX video stores a plain MP4 after its header; the box
// starts 4 bytes before the "ftyp" tag.
inline int64_t findMp4(const uint8_t* head, size_t length) {
    static constexpr uint8_t kTag[] = {'f', 't', 'y', 'p'};
    const uint8_t* found = std::search(head, head + length, std::begin(kTag), std::end(kTag));
    if (found == head + length || found - head < 4) return -1;
    return (found - head) - 4;
}

}  // namespace wallpaper_engine
