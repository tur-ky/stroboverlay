#include "core/test_view.h"

#include <cmath>
#include <cstdio>

#include "imgui.h"

namespace {

// The dot runs along the middle of the screen, from the left margin to the line.
const float kStartFraction = 0.15f;
const float kLineFraction = 0.85f;
const float kDotRadius = 9.0f;
const float kLineHalfHeight = 70.0f;
const float kLineThickness = 2.0f;

}  // namespace

void DrawAnticipationTest(const AnticipationView& view, float dpiScale) {
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const ImU32 white = IM_COL32(255, 255, 255, 255);
    const ImU32 grey = IM_COL32(140, 140, 140, 255);

    draw->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 255));

    const float y = size.y * 0.5f;
    const float startX = size.x * kStartFraction;
    const float lineX = size.x * kLineFraction;
    const float half = kLineHalfHeight * dpiScale;
    draw->AddLine(ImVec2(lineX, y - half), ImVec2(lineX, y + half), white, kLineThickness * dpiScale);
    if (view.dotVisible) {
        const float x = startX + static_cast<float>(view.position) * (lineX - startX);
        draw->AddCircleFilled(ImVec2(x, y), kDotRadius * dpiScale, white, 24);
    }

    char text[96];
    snprintf(text, sizeof(text), "Dot %d of %d. Click or press Space when it reaches the line. Esc stops.",
             view.trial, kTestTrials);
    draw->AddText(ImVec2(24.0f * dpiScale, size.y - 48.0f * dpiScale), grey, text);
    if (view.hasLast) {
        if (view.last.miss) {
            snprintf(text, sizeof(text), "Missed");
        } else {
            snprintf(text, sizeof(text), "%.0f ms %s", std::fabs(view.last.errorMs),
                     view.last.errorMs < 0 ? "early" : "late");
        }
        draw->AddText(ImVec2(lineX - 24.0f * dpiScale, y + half + 16.0f * dpiScale), grey, text);
    }
}
