#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace puppet_margins {
// How far a posed puppet reaches past its layer on each side, in layer pixels.
struct Margins {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

inline constexpr int kStep = 64;  // rounding, so small movements keep the same target
inline constexpr int kMaxTargetSide = 8192;

struct Overflow {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
};

inline void addVertex(Overflow& past, float x, float y, int width, int height) {
    past.left = std::max(past.left, -x);
    past.right = std::max(past.right, x - (float)width);
    past.top = std::max(past.top, -y);
    past.bottom = std::max(past.bottom, y - (float)height);
}

inline Overflow farthestPast(const std::vector<float>& positions, int width, int height) {
    Overflow past;
    for (size_t i = 0; i + 1 < positions.size(); i += 3) {
        const float x = positions[i];
        const float y = positions[i + 1];
        if (!std::isfinite(x) || !std::isfinite(y)) continue;
        addVertex(past, x, y, width, height);
    }
    return past;
}

inline int maxMarginFor(int side) {
    return std::max(0, (kMaxTargetSide - side) / 2);
}

inline int sideMargin(float overflow, int side, int held) {
    const float rounded = std::ceil(overflow / (float)kStep) * (float)kStep;
    const float capped = std::min(rounded, (float)maxMarginFor(side));
    return std::max(held, (int)capped);
}

// Margins only grow, so an animation does not recreate its target every frame.
inline Margins grown(const Margins& held, const std::vector<float>& positions, int width, int height) {
    const Overflow past = farthestPast(positions, width, height);
    Margins out;
    out.left = sideMargin(past.left, width, held.left);
    out.top = sideMargin(past.top, height, held.top);
    out.right = sideMargin(past.right, width, held.right);
    out.bottom = sideMargin(past.bottom, height, held.bottom);
    return out;
}
}  // namespace puppet_margins
