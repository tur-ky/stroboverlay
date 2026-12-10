#include "core/progress_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/menu_widgets.h"
#include "core/test_view.h"
#include "imgui.h"

namespace {

const float kChartHeight = 110.0f;
const ImVec4 kWhite(1, 1, 1, 1);
const ImVec4 kGrey(0.55f, 0.55f, 0.55f, 1);

std::string DateOf(const std::string& when) {
    return when.substr(0, 10);
}

void DrawChart(const std::vector<float>& series) {
    if (series.size() < 2) {
        MenuHint("Do two tests to see the chart.");
        return;
    }
    const std::vector<float> best = RunningBest(series);
    const float top = *std::max_element(series.begin(), series.end()) * 1.1f;
    const ImVec2 size(ImGui::GetContentRegionAvail().x, kChartHeight * ImGui::GetStyle().FontScaleDpi);
    const ImVec2 at = ImGui::GetCursorPos();
    const int count = static_cast<int>(series.size());

    // Two plots on the same spot and scale: the record in grey underneath, each test in white.
    ImGui::PushStyleColor(ImGuiCol_PlotLines, kGrey);
    ImGui::PlotLines("##best", best.data(), count, 0, nullptr, 0.0f, top, size);
    ImGui::PopStyleColor();
    ImGui::SetCursorPos(at);
    ImGui::PushStyleColor(ImGuiCol_PlotLines, kWhite);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PlotLines("##scores", series.data(), count, 0, nullptr, 0.0f, top, size);
    ImGui::PopStyleColor(2);
    MenuHint("White: each test. Grey: your best so far. Lower is better.");
}

void DrawAnticipation(MenuContext& ctx, MenuActions& actions) {
    const ProgressState& p = *ctx.progress;

    const BestScore best = BestForVersion(p.scores, kTestVersion);
    char text[160];
    if (best.has) {
        snprintf(text, sizeof(text), "Best  %.1f ms  (%s)", best.meanAbsMs, DateOf(best.when).c_str());
        MenuLabel(text);
    } else {
        MenuLabel("No score yet");
    }
    if (p.newBest) MenuLabel("New best");

    for (auto it = p.scores.rbegin(); it != p.scores.rend(); ++it) {
        if (it->version != kTestVersion) continue;
        // Early or late tells you which way to correct, so it sits next to the score.
        snprintf(text, sizeof(text), "Last  %.1f ms  (%.0f ms %s%s)", it->meanAbsMs,
                 std::fabs(it->meanSignedMs), it->meanSignedMs < 0 ? "early" : "late",
                 it->misses ? ", with misses" : "");
        MenuLabel(text);
        break;
    }

    DrawChart(ScoreSeries(p.scores, kTestVersion));

    MenuHint("A dot moves toward a line and vanishes. Click where it would reach the line.");
    const bool blocked = ctx.running;
    if (blocked) ImGui::BeginDisabled();
    if (MenuButton("Start test")) actions.progress.startTest = true;
    if (blocked) {
        ImGui::EndDisabled();
        MenuHint("Stop the strobe first.");
    }
}

}  // namespace

void DrawProgress(MenuContext& ctx, MenuActions& actions) {
    if (!ctx.progress) return;
    DrawAnticipation(ctx, actions);
}

MenuActions DrawRunningTest(MenuContext& ctx) {
    MenuActions actions;
    DrawAnticipationTest(ctx.progress->testView, ctx.dpiScale);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) actions.progress.cancelTest = true;
    return actions;
}
