#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "core/session_plan.h"
#include "core/strobe_clock.h"

enum class FillKind { Color, Image };
enum class MaskSource { Image, Shape };

// Everything a profile stores. Paths are relative to the exe folder.
struct StrobeSettings {
    TimingSettings timing;
    bool refreshAuto = false;
    FillKind fill = FillKind::Color;
    uint32_t colorRgb = 0x000000;
    std::wstring imageFile;
    bool maskEnabled = false;
    std::wstring maskFile;
    bool maskInvert = false;
    // Shape source: percentages of the monitor height. Strength scales the whole
    // mask. noShape is a uniform dim with no clear area.
    MaskSource maskSource = MaskSource::Image;
    int maskRadiusPct = 6;
    int maskFeatherPct = 3;
    int maskStrengthPct = 100;
    bool maskNoShape = false;
    SessionPlan session;
};

struct Hotkey {
    UINT mods = 0;
    UINT vk = 0;
};

struct AppSettings {
    StrobeSettings strobe;
    std::wstring monitor;  // Device name such as \\.\DISPLAY1. Empty means primary.
    bool pauseOnFocusLoss = true;  // Pause the strobe while another window has the focus.
    Hotkey toggle{MOD_CONTROL | MOD_SHIFT, '3'};
    Hotkey panic{MOD_CONTROL | MOD_SHIFT, '5'};
    Hotkey showGui{MOD_CONTROL | MOD_SHIFT, '1'};
    // Step through the profiles in name order, so Level 1 to Level 8 go up one at a time.
    Hotkey previousProfile{MOD_CONTROL | MOD_SHIFT, '2'};
    Hotkey nextProfile{MOD_CONTROL | MOD_SHIFT, '4'};
    std::wstring currentProfile;  // Last profile loaded or saved, where stepping starts.
    bool levelsSeeded = false;  // Level 1 to 8 are written once, so deleting one sticks.
};

AppSettings LoadAppSettings(const std::wstring& iniPath);
// A hotkey whose text in config.ini already reads back the same is left as typed.
void SaveAppSettings(const std::wstring& iniPath, const AppSettings& settings);

StrobeSettings LoadProfile(const std::wstring& path, const StrobeSettings& base);
void SaveProfile(const std::wstring& path, const StrobeSettings& settings);
std::vector<std::wstring> ListProfiles(const std::wstring& dir);
bool IsValidProfileName(const std::wstring& name);
// The profile one step from `current` in `profiles` (sorted), or empty past either end.
// With no current profile, or one that is gone, next gives the first and previous the last.
std::wstring StepProfile(const std::vector<std::wstring>& profiles, const std::wstring& current,
                         int direction);

bool ParseHotkey(const std::wstring& text, Hotkey& out);

// Durations for these settings, using the monitor's rate when refresh is auto.
Durations StrobeDurations(const StrobeSettings& settings, double monitorHz);

// Turns off any fill or mask whose file is missing, keeping the saved path so
// restoring the file works. Returns a warning naming the file, or empty.
std::wstring ProbeMissingAssets(const std::wstring& exeDir, StrobeSettings& settings);

// True when a change means the strobe bitmap has to be rebuilt.
bool NeedsRecompose(const StrobeSettings& before, const StrobeSettings& after);
