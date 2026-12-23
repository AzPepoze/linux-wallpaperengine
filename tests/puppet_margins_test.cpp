#include "wallpaper/2d/layers/image/puppet_margins.h"

#include <cmath>
#include <limits>

#include "test_util.h"

namespace {
constexpr int kWidth = 512;
constexpr int kHeight = 256;

puppet_margins::Margins none() {
    return {};
}

puppet_margins::Margins at(const std::vector<float>& positions, int width = kWidth, int height = kHeight) {
    return puppet_margins::grown(none(), positions, width, height);
}
}  // namespace

int main() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    const puppet_margins::Margins inside = at({0.0f, 0.0f, 0.0f, kWidth - 1.0f, kHeight - 1.0f, 0.0f});
    CHECK(inside.left == 0 && inside.top == 0 && inside.right == 0 && inside.bottom == 0);

    const puppet_margins::Margins edge = at({0.0f, 0.0f, 0.0f, (float)kWidth, (float)kHeight, 0.0f});
    CHECK(edge.left == 0 && edge.top == 0 && edge.right == 0 && edge.bottom == 0);

    const puppet_margins::Margins left = at({-1.0f, 10.0f, 0.0f});
    CHECK(left.left == puppet_margins::kStep);
    CHECK(left.top == 0 && left.right == 0 && left.bottom == 0);

    const puppet_margins::Margins top = at({10.0f, -146.5f, 0.0f});
    CHECK(top.top == 192);
    CHECK(top.left == 0 && top.right == 0 && top.bottom == 0);

    const puppet_margins::Margins held = puppet_margins::grown({128, 0, 0, 64}, {0.0f, 0.0f, 0.0f}, kWidth, kHeight);
    CHECK(held.left == 128 && held.top == 0 && held.right == 0 && held.bottom == 64);

    const puppet_margins::Margins wide = at({1e9f, 0.0f, 0.0f, -1e9f, 0.0f, 0.0f}, 8192, 256);
    CHECK(wide.right == 0 && wide.left == 0);

    const puppet_margins::Margins tall = at({10.0f, 1e9f, 0.0f}, 256, 4096);
    CHECK(tall.bottom == 2048);

    const puppet_margins::Margins ignored = at({nan, 0.0f, 0.0f, 0.0f, nan, 0.0f, inf, 0.0f, 0.0f, 0.0f, -inf, 0.0f});
    CHECK(ignored.left == 0 && ignored.top == 0 && ignored.right == 0 && ignored.bottom == 0);

    return test::finish("puppet margins checks");
}
