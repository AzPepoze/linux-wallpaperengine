#ifndef LAYER_OPTIONS_H
#define LAYER_OPTIONS_H

#include <stdint.h>

#include <string>
#include <vector>

// Pure helpers for the wlr-layer-shell command line options. Numeric values match the protocol enums.
namespace layer_options {

enum class Layer : uint32_t { Background = 0, Bottom = 1, Top = 2, Overlay = 3 };

constexpr uint32_t kAnchorTop = 1;
constexpr uint32_t kAnchorBottom = 2;
constexpr uint32_t kAnchorLeft = 4;
constexpr uint32_t kAnchorRight = 8;
constexpr uint32_t kAnchorAll = kAnchorTop | kAnchorBottom | kAnchorLeft | kAnchorRight;

// An empty name selects the background layer.
bool parseLayer(const std::string& name, Layer& out);

bool parseSize(const std::string& text, int& width, int& height);

// Accepts "all" or edges joined by '-' or ',', e.g. "top-left".
bool parseAnchor(const std::string& text, uint32_t& mask);

int findOutput(const std::vector<std::string>& names, const std::string& wanted);

constexpr uint32_t kScaleUnit = 120;

int scaledSize(int logical, uint32_t scale120);

}  // namespace layer_options

#endif  // LAYER_OPTIONS_H
