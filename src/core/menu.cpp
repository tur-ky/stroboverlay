#include "core/menu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/hotkeys.h"
#include "core/menu_widgets.h"
#include "core/progress_view.h"
#include "imgui.h"

std::vector<std::string>* g_menuTextLog = nullptr;

namespace {

const float kPanelWidth = 420.0f;
const float kPanelHeight = 460.0f;
const float kPanelMargin = 24.0f;
const float kRailWidth = 48.0f;
const float kContentPadding = 16.0f;
const float kTypedWidth = 96.0f;
const float kQuitWidth = 64.0f;
const float kThumbnailPixels = 72.0f;
const float kColorPickerWidth = 220.0f;
const double kSliderMaxMs = 2000.0;
const int kSliderMaxFrames = 2000;

struct RailItem {
    MenuSection section;
    const char* icon;
    const char* name;
};

const RailItem kRail[] = {
    {MenuSection::Timing, "\xEE\xA4\x96", "Timing"},
    {MenuSection::Appearance, "\xEE\x9E\x90", "Appearance"},
    {MenuSection::Mask, "\xEE\xA2\x90", "Mask"},
    {MenuSection::Profiles, "\xEE\xA3\xB1", "Profiles"},
    {MenuSection::Display, "\xEE\x9F\xB4", "Display"},
    {MenuSection::Session, "\xEE\xA0\xA3", "Session"},
    {MenuSection::Progress, "\xEE\xA7\x92", "Progress"},
    {MenuSection::Hotkeys, "\xEE\x9D\xA5", "Hotkeys"},
};

void Log(const char* text) {
    if (g_menuTextLog) g_menuTextLog->push_back(text);
}

void Label(const char* text) {
    Log(text);
    ImGui::TextUnformatted(text);
}

void Hint(const char* text) {
    Log(text);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
}

bool LoggedButton(const char* text, const ImVec2& size = ImVec2(0, 0)) {
    Log(text);
    return ImGui::Button(text, size);
}

// One side of a two-way switch. The active side is white on black's inverse.
bool Segment(const char* text, bool active) {
    Log(text);
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 1, 1, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 1));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 1));
    }
    bool pressed = ImGui::Button(text);
    if (active) ImGui::PopStyleColor(4);
    return pressed;
}

bool DurationMs(const char* label, const char* id, double& value) {
    Label(label);
    ImGui::PushID(id);
    bool changed = false;
    const double lo = 0.0;
    const float typedWidth = kTypedWidth * ImGui::GetStyle().FontScaleDpi;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - typedWidth - ImGui::GetStyle().ItemSpacing.x);
    changed |= ImGui::SliderScalar("##slider", ImGuiDataType_Double, &value, &lo, &kSliderMaxMs, "");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(typedWidth);
    changed |= ImGui::InputDouble("##typed", &value, 0.0, 0.0, "%.1f ms");
    ImGui::PopID();
    return changed;
}

bool DurationFrames(const char* label, const char* id, int& value) {
    Label(label);
    ImGui::PushID(id);
    bool changed = false;
    const float typedWidth = kTypedWidth * ImGui::GetStyle().FontScaleDpi;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - typedWidth - ImGui::GetStyle().ItemSpacing.x);
    changed |= ImGui::SliderInt("##slider", &value, 0, kSliderMaxFrames, "");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(typedWidth);
    changed |= ImGui::InputInt("##typed", &value, 0, 0);
    ImGui::PopID();
    return changed;
}

void DrawTiming(MenuContext& ctx, MenuActions& actions) {
    StrobeSettings& s = ctx.settings->strobe;
    TimingSettings& t = s.timing;
    bool changed = false;

    if (Segment("ms", t.mode == TimingMode::Ms)) {
        t.mode = TimingMode::Ms;
        changed = true;
    }
    ImGui::SameLine();
    if (Segment("frames", t.mode == TimingMode::Frames)) {
        t.mode = TimingMode::Frames;
        changed = true;
    }

    if (t.mode == TimingMode::Ms) {
        changed |= DurationMs("Strobe", "strobe", t.onMs);
        changed |= DurationMs("Game visible", "visible", t.offMs);
    } else {
        changed |= DurationFrames("Strobe", "strobe", t.onFrames);
        changed |= DurationFrames("Game visible", "visible", t.offFrames);

        char text[64];
        snprintf(text, sizeof(text), "Match monitor (%.0f Hz)", ctx.detectedHz);
        Log(text);
        changed |= ImGui::Checkbox(text, &s.refreshAuto);
        if (!s.refreshAuto) {
            ImGui::SetNextItemWidth(-1.0f);
            changed |= ImGui::InputDouble("##refresh", &t.refreshHz, 0.0, 0.0, "%.2f Hz");
        }
    }

    Label("Jitter");
    const double jitterLo = 0.0, jitterHi = 90.0;
    ImGui::SetNextItemWidth(-1.0f);
    changed |= ImGui::SliderScalar("##jitter", ImGuiDataType_Double, &t.jitterPct, &jitterLo,
                                   &jitterHi, "%.0f%%");

    if (changed) {
        ClampTiming(t);
        actions.strobeSettingsChanged = true;
    }

    const FlashRate rate = ComputeFlashRate(StrobeDurations(s, ctx.detectedHz));
    char text[64];
    if (rate.kind == FlashRate::Kind::NoStrobe) {
        snprintf(text, sizeof(text), "No strobe, game visible");
    } else if (rate.kind == FlashRate::Kind::Solid) {
        snprintf(text, sizeof(text), "Solid, game hidden");
    } else {
        const char* fmt = rate.hz >= 100.0 ? "%.0f" : (rate.hz >= 1.0 ? "%.1f" : "%.2f");
        char hz[16];
        snprintf(hz, sizeof(hz), fmt, rate.hz);
        snprintf(text, sizeof(text), "%s%s Hz, %.0f%% duty", t.jitterPct > 0.0 ? "About " : "", hz,
                 rate.dutyPct);
    }
    Hint(text);
}

void DrawThumbnails(MenuContext& ctx, const std::vector<std::wstring>& files, std::wstring& selected,
                    bool& changed) {
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const float size = kThumbnailPixels * scale;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float cell = size + 4.0f * scale + gap;
    const float avail = ImGui::GetContentRegionAvail().x;
    float x = 0.0f;

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f * scale, 2.0f * scale));
    for (const std::wstring& file : files) {
        if (x > 0.0f && x + cell - gap <= avail) {
            ImGui::SameLine();
        } else {
            x = 0.0f;
        }

        void* texture = ctx.thumbnail ? ctx.thumbnail(file) : nullptr;
        const bool active = file == selected;
        ImGui::PushID(reinterpret_cast<const char*>(file.c_str()),
                      reinterpret_cast<const char*>(file.c_str() + file.size()));
        ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(1, 1, 1, 1) : ImVec4(0.14f, 0.14f, 0.14f, 1));
        if (ImGui::ImageButton("thumb", reinterpret_cast<ImTextureID>(texture), ImVec2(size, size))) {
            selected = file;
            changed = true;
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
        x += cell;
    }
    ImGui::PopStyleVar();
}

void DrawAppearance(MenuContext& ctx, MenuActions& actions) {
    StrobeSettings& s = ctx.settings->strobe;
    bool changed = false;
    if (Segment("Color", s.fill == FillKind::Color)) {
        s.fill = FillKind::Color;
        changed = true;
    }
    ImGui::SameLine();
    if (Segment("Image", s.fill == FillKind::Image)) {
        s.fill = FillKind::Image;
        changed = true;
    }

    if (s.fill == FillKind::Color) {
        float rgb[3] = {((s.colorRgb >> 16) & 0xFF) / 255.0f, ((s.colorRgb >> 8) & 0xFF) / 255.0f,
                        (s.colorRgb & 0xFF) / 255.0f};
        ImGui::SetNextItemWidth(kColorPickerWidth * ImGui::GetStyle().FontScaleDpi);
        if (ImGui::ColorPicker3("##color", rgb,
                                ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoLabel |
                                    ImGuiColorEditFlags_DisplayHex)) {
            const uint32_t r = static_cast<uint32_t>(rgb[0] * 255.0f + 0.5f);
            const uint32_t g = static_cast<uint32_t>(rgb[1] * 255.0f + 0.5f);
            const uint32_t b = static_cast<uint32_t>(rgb[2] * 255.0f + 0.5f);
            s.colorRgb = (r << 16) | (g << 8) | b;
            changed = true;
        }
    } else {
        if (ctx.images.empty()) Hint("Import an image to draw it on each strobe.");
        DrawThumbnails(ctx, ctx.images, s.imageFile, changed);
        if (LoggedButton("Import image")) actions.importImage = true;
    }
    if (changed) actions.strobeSettingsChanged = true;
}

bool PercentSlider(const char* label, const char* id, int& value, int hi) {
    Label(label);
    ImGui::SetNextItemWidth(-1.0f);
    return ImGui::SliderInt(id, &value, 0, hi, "%d%%", ImGuiSliderFlags_AlwaysClamp);
}

// A preset sets every shape value and turns the mask on, so one click is enough.
bool ShapePreset(StrobeSettings& s, const char* name, int radius, int feather, int strength,
                 bool noShape, bool invert) {
    if (!LoggedButton(name)) return false;
    s.maskEnabled = true;
    s.maskRadiusPct = radius;
    s.maskFeatherPct = feather;
    s.maskStrengthPct = strength;
    s.maskNoShape = noShape;
    s.maskInvert = invert;
    return true;
}

void DrawMask(MenuContext& ctx, MenuActions& actions) {
    StrobeSettings& s = ctx.settings->strobe;
    bool changed = false;
    if (Segment("Image", s.maskSource == MaskSource::Image)) {
        s.maskSource = MaskSource::Image;
        changed = true;
    }
    ImGui::SameLine();
    if (Segment("Shape", s.maskSource == MaskSource::Shape)) {
        s.maskSource = MaskSource::Shape;
        changed = true;
    }

    Log("Use mask");
    changed |= ImGui::Checkbox("Use mask", &s.maskEnabled);
    Log("Invert");
    changed |= ImGui::Checkbox("Invert", &s.maskInvert);

    if (s.maskSource == MaskSource::Image) {
        Hint("White draws the strobe, black leaves the game visible.");
        if (ctx.masks.empty()) Hint("Import a black and white image to use it here.");
        DrawThumbnails(ctx, ctx.masks, s.maskFile, changed);
        if (LoggedButton("Import mask")) actions.importMask = true;
    } else {
        changed |= ShapePreset(s, "Crosshair", 4, 2, 100, false, false);
        ImGui::SameLine();
        changed |= ShapePreset(s, "Tunnel", 25, 15, 100, false, false);
        ImGui::SameLine();
        changed |= ShapePreset(s, "Peripheral", 25, 10, 100, false, true);
        ImGui::SameLine();
        changed |= ShapePreset(s, "Even dim", 0, 0, 50, true, false);
        if (!s.maskNoShape) {
            changed |= PercentSlider("Size", "##size", s.maskRadiusPct, 100);
            changed |= PercentSlider("Soft edge", "##edge", s.maskFeatherPct, 100);
        }
        changed |= PercentSlider("Strength", "##strength", s.maskStrengthPct, 100);
        Hint("Size is a share of the screen height. Invert strobes the middle instead.");
    }
    if (changed) actions.strobeSettingsChanged = true;
}

std::wstring ToWide(const char* utf8) {
    wchar_t buf[128] = {0};
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, 127);
    return buf;
}

std::string ToUtf8(const std::wstring& wide) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return "";
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, out.data(), n, nullptr, nullptr);
    out.resize(static_cast<size_t>(n - 1));
    return out;
}

void DrawProfiles(MenuContext& ctx, MenuActions& actions) {
    static std::wstring selected;
    static char nameBuffer[65] = {0};
    static ConfirmState confirm;
    static ConfirmState overwrite;
    static bool nameRejected = false;

    if (ctx.profiles.empty()) Hint("Save your current settings as a profile.");
    const float listHeight = 170.0f * ImGui::GetStyle().FontScaleDpi;
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::BeginChild("list", ImVec2(0.0f, listHeight), ImGuiChildFlags_Borders);
    ImGui::PopStyleVar();
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    for (const std::wstring& name : ctx.profiles) {
        const std::string label = ToUtf8(name);
        Log(label.c_str());
        // ImGui cuts a label at "##", so the row gets an id of its own and draws the name as text.
        ImGui::PushID(label.c_str());
        const ImVec2 row = ImGui::GetCursorPos();
        if (ImGui::Selectable("##row", name == selected)) selected = name;
        ImGui::SetCursorPos(row);
        ImGui::TextUnformatted(label.c_str());
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();

    if (LoggedButton("Load") && !selected.empty()) actions.loadProfile = selected;
    ImGui::SameLine();
    if (LoggedButton("Save") && !selected.empty()) actions.saveProfile = selected;
    ImGui::SameLine();
    const bool confirming = !selected.empty() && confirm.pending == selected;
    if (LoggedButton(confirming ? "Confirm delete" : "Delete") && !selected.empty() &&
        confirm.Request(selected)) {
        actions.deleteProfile = selected;
        selected.clear();
    }

    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x -
                            78.0f * ImGui::GetStyle().FontScaleDpi);
    ImGui::InputTextWithHint("##name", "aim warmup", nameBuffer, sizeof(nameBuffer));
    ImGui::SameLine();
    const std::wstring typed = ToWide(nameBuffer);
    const bool overwriting = !typed.empty() && overwrite.pending == typed;
    if (LoggedButton(overwriting ? "Overwrite" : "Save as")) {
        nameRejected = !IsValidProfileName(typed);
        // Profile files are case-insensitive, so "level 1" is Level 1.
        const bool exists =
            std::any_of(ctx.profiles.begin(), ctx.profiles.end(), [&typed](const std::wstring& p) {
                return _wcsicmp(p.c_str(), typed.c_str()) == 0;
            });
        if (!nameRejected && (!exists || overwrite.Request(typed))) {
            actions.saveProfile = typed;
            selected = typed;
            nameBuffer[0] = 0;
            overwrite.pending.clear();
        }
    }
    if (overwriting) Hint("A profile has that name. Click Overwrite to replace it.");
    if (nameRejected) Hint("Use a name without \\ / : * ? \" < > |");
}

void DrawDisplay(MenuContext& ctx, MenuActions& actions) {
    Label("Show the overlay on");
    for (const MonitorInfo& m : ctx.monitors) {
        char text[200];
        snprintf(text, sizeof(text), "%s  %dx%d  %.0f Hz##%s", ToUtf8(m.label).c_str(),
                 static_cast<int>(m.rect.right - m.rect.left),
                 static_cast<int>(m.rect.bottom - m.rect.top), m.refreshHz,
                 ToUtf8(m.device).c_str());
        Log(text);
        if (ImGui::Selectable(text, m.device == ctx.activeMonitor)) actions.selectMonitor = m.device;
    }

    ImGui::Spacing();
    Log("Pause when I switch windows");
    ImGui::Checkbox("Pause when I switch windows", &ctx.settings->pauseOnFocusLoss);
    Hint("The strobe resumes when you go back.");
}

// A label with two number boxes beside it, for from and to or work and rest.
const float kPairLabelWidth = 150.0f;

bool PairRow(const char* label, const char* id, const char* format, double& a, double& b) {
    const float scale = ImGui::GetStyle().FontScaleDpi;
    Label(label);
    ImGui::SameLine(kPairLabelWidth * scale);
    ImGui::PushID(id);
    const float width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.0f;
    bool changed = false;
    ImGui::SetNextItemWidth(width);
    changed |= ImGui::InputDouble("##a", &a, 0.0, 0.0, format);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(width);
    changed |= ImGui::InputDouble("##b", &b, 0.0, 0.0, format);
    ImGui::PopID();
    return changed;
}

bool WholeRow(const char* label, const char* id, int& value) {
    Label(label);
    ImGui::SameLine(kPairLabelWidth * ImGui::GetStyle().FontScaleDpi);
    ImGui::PushID(id);
    ImGui::SetNextItemWidth(-1.0f);
    const bool changed = ImGui::InputInt("##value", &value, 0, 0);
    ImGui::PopID();
    return changed;
}

void DrawSession(MenuContext& ctx, MenuActions& actions) {
    SessionPlan& p = ctx.settings->strobe.session;
    const bool frames = ctx.settings->strobe.timing.mode == TimingMode::Frames;

    if (ctx.sessionActive) {
        char text[96];
        const int left = static_cast<int>(ctx.sessionSecondsLeft + 0.5);
        snprintf(text, sizeof(text), "Step %d of %d, %d:%02d left", ctx.sessionStep + 1,
                 ctx.sessionSteps, left / 60, left % 60);
        Label(text);
        if (ctx.sessionResting) Hint("Resting. The game is visible until the next round.");
        Hint("Stop it with the button below or your toggle hotkey.");
        return;
    }

    bool changed = false;
    Log("Ramp the timing");
    changed |= ImGui::Checkbox("Ramp the timing", &p.ramp);
    if (p.ramp) {
        const char* format = frames ? "%.0f" : "%.1f";
        changed |= PairRow("Strobe from, to", "strobe", format, p.strobeFrom, p.strobeTo);
        changed |= PairRow("Game visible from, to", "visible", format, p.visibleFrom, p.visibleTo);
        changed |= WholeRow("Steps", "steps", p.steps);
        Hint(frames ? "Values are in frames." : "Values are in ms.");
    }
    changed |= WholeRow("Length (minutes)", "minutes", p.minutes);
    double work = p.workSeconds, rest = p.restSeconds;
    if (PairRow("Work, rest (seconds)", "interval", "%.0f", work, rest)) {
        p.workSeconds = static_cast<int>(work);
        p.restSeconds = static_cast<int>(rest);
        changed = true;
    }
    Hint("Rest 0 means no breaks. Rests count toward the length.");
    if (changed) ClampSession(p);

    if (LoggedButton("Start session")) actions.startSession = true;
}

void DrawHotkeys(MenuContext& ctx, MenuActions& actions) {
    const float labelWidth = 170.0f * ImGui::GetStyle().FontScaleDpi;
    for (int i = 0; i < kHotkeyActionCount; ++i) {
        const HotkeyAction action = static_cast<HotkeyAction>(i);
        const bool capturing = ctx.capturingHotkey == i;
        Label(HotkeyActionLabel(action));
        ImGui::SameLine(labelWidth);
        const std::string keys =
            capturing ? "Press keys..." : ToUtf8(FormatHotkey(HotkeyOf(*ctx.settings, action)));
        ImGui::PushID(i);
        if (LoggedButton(keys.c_str(), ImVec2(-1.0f, 0.0f))) {
            if (capturing) {
                actions.cancelCapture = true;
            } else {
                actions.captureHotkey = i;
            }
        }
        ImGui::PopID();
    }
    if (ctx.capturingHotkey >= 0) Hint("Press the new keys. Esc cancels.");
    if (!ctx.hotkeyNote.empty()) Hint(ToUtf8(ctx.hotkeyNote).c_str());
    Hint("Next and previous profile go through Profiles in name order.");
    if (LoggedButton("Reset to defaults")) actions.resetHotkeys = true;
}

void DrawContent(MenuContext& ctx, MenuSection section, MenuActions& actions) {
    switch (section) {
        case MenuSection::Timing:
            DrawTiming(ctx, actions);
            break;
        case MenuSection::Appearance:
            DrawAppearance(ctx, actions);
            break;
        case MenuSection::Mask:
            DrawMask(ctx, actions);
            break;
        case MenuSection::Profiles:
            DrawProfiles(ctx, actions);
            break;
        case MenuSection::Display:
            DrawDisplay(ctx, actions);
            break;
        case MenuSection::Session:
            DrawSession(ctx, actions);
            break;
        case MenuSection::Progress:
            DrawProgress(ctx, actions);
            break;
        case MenuSection::Hotkeys:
            DrawHotkeys(ctx, actions);
            break;
    }
}

void DrawRail(MenuSection& section, float height) {
    ImGui::BeginChild("rail", ImVec2(kRailWidth * ImGui::GetStyle().FontScaleDpi, height));
    const float scale = ImGui::GetStyle().FontScaleDpi;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    draw->AddRectFilled(origin, ImVec2(origin.x + kRailWidth * scale, origin.y + height),
                        ImGui::GetColorU32(ImGuiCol_FrameBg), 8.0f * scale,
                        ImDrawFlags_RoundCornersLeft);

    ImGui::SetCursorPosY(8.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    for (const RailItem& item : kRail) {
        const bool active = item.section == section;
        ImGui::PushID(item.name);
        ImGui::SetCursorPosX(6.0f * scale);
        ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(1, 1, 1, 1) : ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                              active ? ImVec4(1, 1, 1, 1) : ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
        ImGui::PushStyleColor(ImGuiCol_Text, active ? ImVec4(0, 0, 0, 1) : ImVec4(1, 1, 1, 1));
        // Without the icon font the glyphs would draw as boxes, so fall back to two letters.
        char letters[3] = {item.name[0], item.name[1], 0};
        const char* face = MenuIconsLoaded() ? item.icon : letters;
        if (ImGui::Button(face, ImVec2(36.0f * scale, 36.0f * scale))) section = item.section;
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", item.name);
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

const char* SectionName(MenuSection section) {
    for (const RailItem& item : kRail) {
        if (item.section == section) return item.name;
    }
    return "";
}

}  // namespace

float MenuScaleForDpi(unsigned dpi) {
    return dpi / 96.0f;
}

void MenuLabel(const char* text) { Label(text); }
void MenuHint(const char* text) { Hint(text); }
bool MenuButton(const char* text) { return LoggedButton(text); }
bool MenuSegment(const char* text, bool active) { return Segment(text, active); }

bool ConfirmState::Request(const std::wstring& name) {
    if (pending == name) {
        pending.clear();
        return true;
    }
    pending = name;
    return false;
}

void ClampTiming(TimingSettings& t) {
    t.onMs = std::clamp(t.onMs, 0.0, 99999.0);
    t.offMs = std::clamp(t.offMs, 0.0, 99999.0);
    t.onFrames = std::clamp(t.onFrames, 0, 9999);
    t.offFrames = std::clamp(t.offFrames, 0, 9999);
    if (!(t.refreshHz > 0.0)) t.refreshHz = 60.0;
    t.refreshHz = std::min(t.refreshHz, 9999.0);
    t.jitterPct = std::isfinite(t.jitterPct) ? std::clamp(t.jitterPct, 0.0, 90.0) : 0.0;
}

MenuActions DrawMenu(MenuContext& ctx, MenuSection& section) {
    if (ctx.progress && ctx.progress->testRunning) return DrawRunningTest(ctx);
    MenuActions actions;
    const float scale = ctx.dpiScale;
    const ImVec2 size(kPanelWidth * scale, kPanelHeight * scale);
    const float padding = kContentPadding * scale;

    ImGui::SetNextWindowPos(ImVec2(kPanelMargin * scale, kPanelMargin * scale));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("Stroboverlay", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoSavedSettings);

    DrawRail(section, size.y);
    ImGui::SameLine(0.0f, 0.0f);

    ImGui::BeginChild("body", ImVec2(0.0f, size.y));
    ImGui::SetCursorPos(ImVec2(padding, padding));
    ImGui::BeginGroup();
    const float contentWidth = ImGui::GetContentRegionAvail().x - padding;
    // Two lines for warnings stay reserved, so the start button never moves.
    const float footer = ImGui::GetFrameHeight() + ImGui::GetTextLineHeightWithSpacing() * 2.0f +
                         padding + 8.0f * scale;
    ImGui::BeginChild("section", ImVec2(contentWidth, size.y - padding - footer));
    Label(SectionName(section));
    ImGui::Separator();
    DrawContent(ctx, section, actions);
    // Leaving the section stops waiting for keys, so typing elsewhere in the menu works.
    if (ctx.capturingHotkey >= 0 && section != MenuSection::Hotkeys) actions.cancelCapture = true;
    ImGui::EndChild();

    const float buttonY = size.y - padding - ImGui::GetFrameHeight();
    if (!ctx.warning.empty()) {
        const std::string text = ToUtf8(ctx.warning);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + contentWidth);
        Hint(text.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::SetCursorPosY(buttonY);
    const float quitWidth = kQuitWidth * scale;
    const float startWidth = contentWidth - quitWidth - ImGui::GetStyle().ItemSpacing.x;
    const char* toggleText = ctx.sessionActive ? "Stop session"
                                               : (ctx.running ? "Stop strobe" : "Start strobe");
    if (LoggedButton(toggleText, ImVec2(startWidth, 0.0f))) {
        actions.toggleStrobe = true;
    }
    ImGui::SameLine();
    if (LoggedButton("Quit", ImVec2(quitWidth, 0.0f))) actions.quit = true;
    ImGui::EndGroup();
    ImGui::EndChild();
    ImGui::End();

    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::GetIO().WantTextInput) {
        actions.closeMenu = true;
    }
    return actions;
}
