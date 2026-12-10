#include <algorithm>
#include <string>
#include <vector>

#include "core/menu.h"
#include "imgui.h"
#include "test.h"

namespace {

// One headless ImGui frame around DrawMenu, with no renderer attached.
struct Frame {
    Frame() {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(1024, 768);
        io.DeltaTime = 1.0f / 60.0f;
        io.Fonts->AddFontDefault();
        ApplyMenuTheme(1.0f);
    }
    ~Frame() { ImGui::DestroyContext(); }

    MenuActions Draw(MenuContext& ctx, MenuSection section, std::vector<std::string>* log) {
        g_menuTextLog = log;
        ImGui::NewFrame();
        MenuActions actions = DrawMenu(ctx, section);
        ImGui::EndFrame();
        g_menuTextLog = nullptr;
        return actions;
    }
};

MenuContext MakeContext(AppSettings& settings) {
    MenuContext ctx;
    ctx.settings = &settings;
    ctx.dpiScale = 1.0f;
    ctx.detectedHz = 399.0;
    return ctx;
}

bool Contains(const std::vector<std::string>& labels, const char* text) {
    return std::find(labels.begin(), labels.end(), text) != labels.end();
}

}  // namespace

TEST(theme_uses_only_greys) {
    Frame frame;
    for (const ImVec4& c : ImGui::GetStyle().Colors) {
        CHECK(c.x == c.y);
        CHECK(c.y == c.z);
    }
}

TEST(timing_labels_say_strobe_and_game_visible) {
    Frame frame;
    AppSettings settings;
    MenuContext ctx = MakeContext(settings);
    std::vector<std::string> labels;
    frame.Draw(ctx, MenuSection::Timing, &labels);
    CHECK(Contains(labels, "Strobe"));
    CHECK(Contains(labels, "Game visible"));
    CHECK(!Contains(labels, "On"));
    CHECK(!Contains(labels, "Off"));
}

TEST(every_section_draws) {
    Frame frame;
    AppSettings settings;
    MenuContext ctx = MakeContext(settings);
    for (MenuSection s : {MenuSection::Timing, MenuSection::Appearance, MenuSection::Mask,
                          MenuSection::Profiles, MenuSection::Display}) {
        frame.Draw(ctx, s, nullptr);
    }
}

TEST(running_state_labels_the_start_button) {
    Frame frame;
    AppSettings settings;
    MenuContext ctx = MakeContext(settings);
    std::vector<std::string> labels;
    frame.Draw(ctx, MenuSection::Timing, &labels);
    CHECK(Contains(labels, "Start strobe"));
    labels.clear();
    ctx.running = true;
    frame.Draw(ctx, MenuSection::Timing, &labels);
    CHECK(Contains(labels, "Stop strobe"));
}

TEST(clamp_keeps_values_config_can_reload) {
    TimingSettings t;
    t.onMs = -3;
    t.offMs = 500000;
    t.onFrames = -1;
    t.offFrames = 50000;
    ClampTiming(t);
    CHECK(t.onMs == 0.0);
    CHECK(t.offMs == 99999.0);
    CHECK(t.onFrames == 0);
    CHECK(t.offFrames == 9999);
}

TEST(delete_needs_second_request_for_same_name) {
    ConfirmState c;
    CHECK(!c.Request(L"a"));
    CHECK(c.Request(L"a"));
    CHECK(!c.Request(L"a"));
    CHECK(!c.Request(L"b"));
    CHECK(c.Request(L"b"));
}

TEST(display_offers_pause_on_focus_loss) {
    Frame frame;
    AppSettings settings;
    MenuContext ctx = MakeContext(settings);
    std::vector<std::string> labels;
    frame.Draw(ctx, MenuSection::Display, &labels);
    CHECK(Contains(labels, "Pause when I switch windows"));
}

TEST(menu_offers_a_way_to_quit) {
    Frame frame;
    AppSettings settings;
    MenuContext ctx = MakeContext(settings);
    std::vector<std::string> labels;
    frame.Draw(ctx, MenuSection::Display, &labels);
    CHECK(Contains(labels, "Quit"));
}

TEST(shape_mask_panel_offers_presets_and_sliders) {
    Frame frame;
    AppSettings settings;
    settings.strobe.maskSource = MaskSource::Shape;
    MenuContext ctx = MakeContext(settings);
    std::vector<std::string> labels;
    frame.Draw(ctx, MenuSection::Mask, &labels);
    for (const char* text : {"Crosshair", "Tunnel", "Peripheral", "Even dim", "Size", "Soft edge",
                             "Strength"}) {
        CHECK(Contains(labels, text));
    }
    CHECK(!Contains(labels, "Import mask"));
    settings.strobe.maskNoShape = true;
    labels.clear();
    frame.Draw(ctx, MenuSection::Mask, &labels);
    CHECK(!Contains(labels, "Size"));
    CHECK(Contains(labels, "Strength"));
}

namespace {

// Text of the flash-rate readout, or empty when none was drawn.
std::string RateText(AppSettings& settings) {
    Frame frame;
    MenuContext ctx = MakeContext(settings);
    std::vector<std::string> labels;
    frame.Draw(ctx, MenuSection::Timing, &labels);
    for (const std::string& l : labels) {
        if (l.find(" Hz,") != std::string::npos || l.find("game ") != std::string::npos ||
            l.find("game,") != std::string::npos) {
            return l;
        }
    }
    return "";
}

}  // namespace

TEST(timing_shows_flash_rate_and_duty) {
    AppSettings s;
    s.strobe.refreshAuto = false;
    s.strobe.timing.mode = TimingMode::Ms;
    s.strobe.timing.onMs = 250;
    s.strobe.timing.offMs = 250;
    CHECK(RateText(s) == "2.0 Hz, 50% duty");
    s.strobe.timing.jitterPct = 10;
    CHECK(RateText(s) == "About 2.0 Hz, 50% duty");
}

TEST(timing_rate_readout_edge_cases) {
    AppSettings s;
    s.strobe.timing.mode = TimingMode::Ms;
    s.strobe.timing.onMs = 100;
    s.strobe.timing.offMs = 0;
    CHECK(RateText(s) == "Solid, game hidden");
    s.strobe.timing.onMs = 0;
    s.strobe.timing.offMs = 100;
    CHECK(RateText(s) == "No strobe, game visible");
    s.strobe.timing.offMs = 0;
    CHECK(RateText(s) == "No strobe, game visible");
}

TEST(timing_has_a_jitter_slider_in_both_modes) {
    for (TimingMode mode : {TimingMode::Ms, TimingMode::Frames}) {
        Frame frame;
        AppSettings settings;
        settings.strobe.timing.mode = mode;
        MenuContext ctx = MakeContext(settings);
        std::vector<std::string> labels;
        frame.Draw(ctx, MenuSection::Timing, &labels);
        CHECK(Contains(labels, "Jitter"));
    }
}

TEST(clamp_limits_jitter) {
    TimingSettings t;
    t.jitterPct = 150;
    ClampTiming(t);
    CHECK(t.jitterPct == 90.0);
    t.jitterPct = -5;
    ClampTiming(t);
    CHECK(t.jitterPct == 0.0);
}

TEST(session_section_offers_start_and_shows_progress) {
    Frame frame;
    AppSettings settings;
    MenuContext ctx = MakeContext(settings);
    std::vector<std::string> labels;
    frame.Draw(ctx, MenuSection::Session, &labels);
    CHECK(Contains(labels, "Start session"));
    CHECK(Contains(labels, "Start strobe"));

    labels.clear();
    ctx.sessionActive = true;
    ctx.sessionStep = 2;
    ctx.sessionSteps = 8;
    ctx.sessionSecondsLeft = 252.0;
    frame.Draw(ctx, MenuSection::Session, &labels);
    CHECK(Contains(labels, "Step 3 of 8, 4:12 left"));
    CHECK(!Contains(labels, "Start session"));
}

TEST(resting_session_still_offers_a_stop_button) {
    Frame frame;
    AppSettings settings;
    MenuContext ctx = MakeContext(settings);
    ctx.sessionActive = true;
    ctx.sessionResting = true;
    ctx.running = false;  // The strobe is off during a rest.
    std::vector<std::string> labels;
    frame.Draw(ctx, MenuSection::Timing, &labels);
    CHECK(Contains(labels, "Stop session"));
    CHECK(!Contains(labels, "Start strobe"));
}

TEST(hotkeys_section_lists_every_hotkey) {
    Frame frame;
    AppSettings settings;
    MenuContext ctx = MakeContext(settings);
    std::vector<std::string> labels;
    frame.Draw(ctx, MenuSection::Hotkeys, &labels);
    for (const char* text : {"Start or stop strobe", "Panic: stop and quit", "Show or hide menu",
                             "Previous profile", "Next profile", "Ctrl+Shift+3", "Ctrl+Shift+4",
                             "Reset to defaults"}) {
        CHECK(Contains(labels, text));
    }
}

TEST(hotkey_capture_shows_waiting_and_ends_when_section_changes) {
    Frame frame;
    AppSettings settings;
    MenuContext ctx = MakeContext(settings);
    ctx.capturingHotkey = 0;
    std::vector<std::string> labels;
    MenuActions actions = frame.Draw(ctx, MenuSection::Hotkeys, &labels);
    CHECK(Contains(labels, "Press keys..."));
    CHECK(!Contains(labels, "Ctrl+Shift+3"));
    CHECK(!actions.cancelCapture);
    labels.clear();
    actions = frame.Draw(ctx, MenuSection::Timing, &labels);
    CHECK(actions.cancelCapture);
}
