#pragma once
#include <functional>
#include <string>
#include <vector>

#include "core/monitors.h"
#include "core/progress_state.h"
#include "core/settings.h"

enum class MenuSection { Timing, Appearance, Mask, Profiles, Display, Session, Progress, Hotkeys };

struct MenuContext {
    AppSettings* settings = nullptr;
    bool running = false;
    // A session can be resting, so the strobe is off while the session is still going.
    bool sessionActive = false, sessionResting = false;
    int sessionStep = 0, sessionSteps = 1;  // Step is zero based.
    double sessionSecondsLeft = 0.0;
    std::vector<MonitorInfo> monitors;
    std::vector<std::wstring> images, masks, profiles;
    std::wstring warning;
    float dpiScale = 1.0f;
    double detectedHz = 60.0;
    std::wstring activeMonitor;
    // Returns an ImTextureID for an asset, so core stays free of graphics types.
    std::function<void*(const std::wstring& relativePath)> thumbnail;
    ProgressState* progress = nullptr;
    // Index of the HotkeyAction waiting for a key press, or -1.
    int capturingHotkey = -1;
    std::wstring hotkeyNote;  // Why the last key press was refused, or empty.
};

struct MenuActions {
    bool strobeSettingsChanged = false, toggleStrobe = false, closeMenu = false, quit = false;
    bool importImage = false, importMask = false, startSession = false;
    std::wstring loadProfile, saveProfile, deleteProfile;
    std::wstring selectMonitor;
    ProgressActions progress;
    int captureHotkey = -1;  // Start waiting for keys for this HotkeyAction index.
    bool cancelCapture = false, resetHotkeys = false;
};

// A delete needs asking for twice, for the same name.
class ConfirmState {
public:
    bool Request(const std::wstring& name);
    std::wstring pending;
};

float MenuScaleForDpi(unsigned dpi);
void ApplyMenuTheme(float dpiScale);
void LoadMenuFonts(float dpiScale);
// Whether LoadMenuFonts found the Segoe MDL2 icon font for the rail.
bool MenuIconsLoaded();
MenuActions DrawMenu(MenuContext& ctx, MenuSection& section);

// Keeps timing inside what LoadAppSettings accepts back from config.ini.
void ClampTiming(TimingSettings& timing);

// When set, section labels are recorded here. Tests use this to read the UI text.
extern std::vector<std::string>* g_menuTextLog;
