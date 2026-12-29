#ifndef UI_COMPONENTS_H
#define UI_COMPONENTS_H

#include <cstdarg>
#include <string>
#include <vector>

#include "imgui.h"
#include "shared/core/build_config.h"

namespace UiComponents {

void SectionHeader(const char* title, const char* subtitle = nullptr);

void PropertyRow(const char* label, const char* value_fmt, ...);

void StatusBadge(const char* label, bool active, const char* active_text, const char* inactive_text = "Disabled");

void MetricCard(const char* label, const char* value, const char* subtext = nullptr,
                ImVec4 accent_color = ImVec4(0.2f, 0.8f, 1.0f, 1.0f));

void TimelinePlot(const char* id, const float* values, int count, int offset, const char* overlay, float scale_min,
                  float scale_max, float height = 65.0f);

void PercentageBar(const char* label, float percentage, float height = 18.0f);

}  // namespace UiComponents

#endif  // UI_COMPONENTS_H
