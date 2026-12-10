// Stroboverlay: a stroboscopic training overlay.

#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <windows.h>

#include <memory>
#include <string>
#include <vector>

#include "app/asset_store.h"
#include "app/dcomp_renderer.h"
#include "app/menu_host.h"
#include "app/notify.h"
#include "app/overlay_window.h"
#include "app/strobe_worker.h"
#include "core/anticipation_test.h"
#include "core/focus.h"
#include "core/hotkeys.h"
#include "core/image_compose.h"
#include "core/levels.h"
#include "core/local_time.h"
#include "core/monitors.h"
#include "core/process_probe.h"
#include "core/score_history.h"
#include "core/session_plan.h"
#include "core/settings.h"
#include "version.h"

namespace {

// RegisterHotKey ids are the HotkeyAction index plus one.
int HotkeyId(HotkeyAction action) { return static_cast<int>(action) + 1; }
const DWORD kMenuFrameMs = 16;
// Timer 1 on the overlay window is the topmost check. A timer message is dispatched in every
// loop, including the idle one and the import dialog, so a session never needs the menu.
const UINT_PTR kSessionTimer = 2;
const UINT kSessionTickMs = 250;

std::wstring ExeDir() {
    wchar_t path[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    wchar_t* slash = wcsrchr(path, L'\\');
    if (slash) slash[1] = L'\0';
    return path;
}

// Test timing comes from QPC, read where the input message arrives.
double TestNow() {
    static const double perSecond = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / perSecond;
}

class App;
App* g_app = nullptr;
void CALLBACK ForegroundProc(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);

class App {
public:
    bool Init(HINSTANCE instance);
    int Run();
    void Shutdown();
    void OnForeground(HWND foreground);

private:
    void ToggleStrobe();
    void SetStrobeWanted(bool wanted);
    void SyncRunning();
    void ApplyDurations();
    void StartSession();
    void EndSession();
    void SessionTick();
    void LoadProfileByName(const std::wstring& name);
    void UpdateFocusTarget();
    bool IsOwnWindow(HWND hwnd) const;
    HWND GameWindow() const;
    void UpdateTray();
    const wchar_t* TrayStatus() const;
    void OnTrayMenu();
    void UpdateVisibility();
    void OpenMenu();
    void CloseMenu();
    void DrawMenuFrame();
    void HandleMessage(const MSG& msg);
    void HandleHotkey(WPARAM id);
    void Quit();
    void Save();
    void Recompose();
    void RefreshAssets();
    void HandleProfiles(const MenuActions& actions);
    std::wstring ProfilePath(const std::wstring& name) const;
    void ImportInto(const wchar_t* subdir, std::wstring& target);
    void ApplyMonitor();
    void RefreshMonitors();
    void RegisterHotkeys();
    void UnregisterHotkeys();
    void StartCapture(int action);
    void EndCapture();
    void OnCaptureKey(UINT vk);
    void ResetHotkeys();
    void StepToProfile(int direction);
    void StartTest();
    void UpdateTest();
    void FinishTest();
    bool RecoverDevice();
    bool HandleWindowMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);

    std::wstring exeDir_;
    AppSettings settings_;
    std::vector<MonitorInfo> monitors_;
    MonitorInfo monitor_{};
    OverlayWindow window_;
    OverlayRenderer renderer_;
    StrobeWorker worker_;
    MenuHost menu_;
    AssetStore assets_;
    std::vector<std::wstring> images_, masks_, profiles_;
    std::wstring warning_, displayWarning_, hotkeyWarning_;
    std::wstring fileWarning_;  // The last import or save that failed, until the next one works.
    // While the Hotkeys section waits for a key press, every hotkey is unregistered so the press
    // arrives as a key message, even when it is one of ours.
    int capturing_ = -1;
    std::wstring hotkeyNote_;
    HWND trayOwner_ = nullptr;
    UINT taskbarCreated_ = 0;
    bool strobeWanted_ = false;
    // Window handles only: the game is whatever was in front, never a process we open.
    HWND focusTarget_ = nullptr;
    HWND lastExternal_ = nullptr;
    bool focusPaused_ = false;
    HWINEVENTHOOK foregroundHook_ = nullptr;
    bool menuOpen_ = false;
    bool quit_ = false;
    bool importing_ = false;
    bool canReopenMenu_ = true;
    bool resting_ = false;
    // A session keeps its own copy of the plan and timing. Writing ramp values into
    // settings_.strobe would save them to config.ini and make the sliders jump.
    bool sessionActive_ = false;
    SessionPlan sessionPlan_;
    TimingSettings sessionBase_;
    SessionState sessionState_;
    double sessionElapsed_ = 0.0;
    ULONGLONG sessionLastTick_ = 0;
    HWND previousForeground_ = nullptr;
    ProgressState progress_;
    std::unique_ptr<AnticipationTest> test_;
};

bool App::Init(HINSTANCE instance) {
    exeDir_ = ExeDir();
    settings_ = LoadAppSettings(exeDir_ + L"config.ini");
    if (SeedLevelProfiles(exeDir_ + L"profiles\\", settings_)) Save();
    monitors_ = EnumerateMonitors();
    if (monitors_.empty()) return false;
    monitor_ = PickMonitor(monitors_, settings_.monitor);
    if (!settings_.monitor.empty() && monitor_.device != settings_.monitor) {
        displayWarning_ = L"Saved monitor isn't connected, using the primary.";
    }

    const RECT& rc = monitor_.rect;
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    auto handler = [this](UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
        return HandleWindowMessage(msg, wp, lp, result);
    };
    if (!window_.Create(instance, rc, handler)) return false;
    trayOwner_ = CreateTrayMenuOwner(instance);
    taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    AddTrayIcon(window_.Handle(), L"strobe off");
    if (!renderer_.Init(window_.Handle(), w, h)) return false;
    assets_.Init(exeDir_, renderer_.Device());
    RefreshAssets();
    Recompose();
    if (!menu_.Init(window_.Handle(), &renderer_, MenuScaleForDpi(GetDpiForWindow(window_.Handle())))) {
        return false;
    }

    if (!worker_.Start([this](bool show) { renderer_.ShowStrobe(show); }, exeDir_ + L"logs\\")) {
        return false;
    }
    ApplyDurations();
    progress_.scores = LoadScores(exeDir_ + L"stats\\test_scores.csv");

    RegisterHotkeys();
    // Out of context: Windows calls back on this thread through the message loop and
    // loads nothing into any other process.
    g_app = this;
    foregroundHook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                      ForegroundProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    lastExternal_ = GameWindow();
    OpenMenu();
    return true;
}

void CALLBACK ForegroundProc(HWINEVENTHOOK, DWORD, HWND hwnd, LONG, LONG, DWORD, DWORD) {
    if (g_app) g_app->OnForeground(hwnd);
}

bool App::IsOwnWindow(HWND hwnd) const {
    return hwnd == window_.Handle() || hwnd == trayOwner_;
}

// The taskbar and tray flyouts take the focus when the tray icon is clicked, but they are not
// the game.
static bool IsShellWindow(HWND hwnd) {
    wchar_t name[64] = {0};
    GetClassNameW(hwnd, name, 63);
    for (const wchar_t* shell : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd",
                                 L"NotifyIconOverflowWindow", L"TopLevelWindowForOverflowXamlIsland"}) {
        if (wcscmp(name, shell) == 0) return true;
    }
    return false;
}

HWND App::GameWindow() const {
    HWND front = GetForegroundWindow();
    if (front && !IsOwnWindow(front) && !IsShellWindow(front)) return front;
    return (lastExternal_ && IsWindow(lastExternal_)) ? lastExternal_ : nullptr;
}

void App::UpdateFocusTarget() {
    if (!strobeWanted_ || !settings_.pauseOnFocusLoss) {
        focusTarget_ = nullptr;
        focusPaused_ = false;
        return;
    }
    // A target that was destroyed stays: the strobe stays paused until it's toggled off.
    if (focusTarget_) return;
    focusTarget_ = menuOpen_ ? previousForeground_ : GameWindow();
    if (focusTarget_ && !IsWindow(focusTarget_)) focusTarget_ = nullptr;
    focusPaused_ = false;
}

void App::OnForeground(HWND foreground) {
    if (foreground && !IsOwnWindow(foreground) && !IsShellWindow(foreground)) {
        lastExternal_ = foreground;
    }
    if (!focusTarget_) return;
    FocusContext context;
    context.target = focusTarget_;
    context.overlay = window_.Handle();
    context.trayOwner = trayOwner_;
    context.targetAlive = IsWindow(focusTarget_) != 0;
    const bool pause = ShouldPauseForFocus(foreground, context, focusPaused_);
    if (pause == focusPaused_) return;
    focusPaused_ = pause;
    SyncRunning();
}

void App::UpdateVisibility() {
    window_.SetVisible(worker_.Running() || menuOpen_);
}

void App::RegisterHotkeys() {
    // Tied to the window, not the thread, so they still arrive while a modal
    // dialog runs its own message loop.
    const auto reg = [this](int id, const Hotkey& key) {
        return RegisterHotKey(window_.Handle(), id, key.mods | MOD_NOREPEAT, key.vk) != 0;
    };
    UnregisterHotkeys();
    bool ok[kHotkeyActionCount] = {};
    std::wstring taken;
    for (int i = 0; i < kHotkeyActionCount; ++i) {
        const HotkeyAction action = static_cast<HotkeyAction>(i);
        ok[i] = reg(HotkeyId(action), HotkeyOf(settings_, action));
        if (ok[i]) continue;
        if (!taken.empty()) taken += L", ";
        taken += FormatHotkey(HotkeyOf(settings_, action));
    }
    canReopenMenu_ = ok[static_cast<int>(HotkeyAction::Panic)] ||
                     ok[static_cast<int>(HotkeyAction::ShowMenu)];
    const std::wstring before = hotkeyWarning_;
    hotkeyWarning_ = taken.empty() ? L""
                                   : L"In use by another app: " + taken + L". Change it in Hotkeys.";
    if (!hotkeyWarning_.empty() && hotkeyWarning_ != before) {
        ShowDesktopNotice(window_.Handle(), L"Stroboverlay", hotkeyWarning_.c_str());
    }
}

void App::UnregisterHotkeys() {
    for (int i = 0; i < kHotkeyActionCount; ++i) {
        UnregisterHotKey(window_.Handle(), HotkeyId(static_cast<HotkeyAction>(i)));
    }
}

void App::StartCapture(int action) {
    if (action < 0 || action >= kHotkeyActionCount) return;
    capturing_ = action;
    hotkeyNote_.clear();
    UnregisterHotkeys();
}

void App::EndCapture() {
    if (capturing_ < 0) return;
    capturing_ = -1;
    RegisterHotkeys();
}

void App::OnCaptureKey(UINT vk) {
    if (vk == VK_ESCAPE) {
        hotkeyNote_.clear();
        EndCapture();
        return;
    }
    Hotkey key;
    if (!HotkeyFromKeyPress(vk, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_MENU) < 0,
                            GetKeyState(VK_SHIFT) < 0,
                            GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0, key)) {
        return;  // A modifier on its own: wait for the key that goes with it.
    }
    const HotkeyAction action = static_cast<HotkeyAction>(capturing_);
    const HotkeyCheck check = CheckHotkey(settings_, action, key);
    if (check != HotkeyCheck::Ok) {
        hotkeyNote_ = std::wstring(FormatHotkey(key)) + L": " + HotkeyCheckReason(check);
        return;
    }
    HotkeyOf(settings_, action) = key;
    hotkeyNote_.clear();
    Save();
    EndCapture();
}

void App::ResetHotkeys() {
    const AppSettings defaults;
    for (int i = 0; i < kHotkeyActionCount; ++i) {
        const HotkeyAction action = static_cast<HotkeyAction>(i);
        HotkeyOf(settings_, action) = HotkeyOf(defaults, action);
    }
    hotkeyNote_.clear();
    capturing_ = -1;
    Save();
    RegisterHotkeys();
}

// Level presets are plain profiles, so stepping through profiles steps through levels.
void App::StepToProfile(int direction) {
    RefreshAssets();
    const std::wstring name = StepProfile(profiles_, settings_.currentProfile, direction);
    if (name.empty()) {
        ShowDesktopNotice(window_.Handle(), L"Stroboverlay",
                          direction > 0 ? L"Already on the last profile." : L"Already on the first profile.");
        return;
    }
    LoadProfileByName(name);
    Save();
    ShowDesktopNotice(window_.Handle(), L"Stroboverlay", (L"Profile: " + name).c_str());
}

// The one place that starts and stops the worker. It also keeps the focus target in step
// with strobeWanted_, so every way of stopping (hotkey, session end, profile load, quit)
// drops the old target and the next start picks the window in front again.
void App::SyncRunning() {
    UpdateFocusTarget();
    const bool run = strobeWanted_ && !resting_ && !focusPaused_;
    const bool wasRunning = worker_.Running();
    if (run) test_.reset();  // The strobe would cover it.
    worker_.SetRunning(run);
    if (!run && wasRunning) DwmFlush();
    UpdateVisibility();
    UpdateTray();
}

void App::UpdateTray() {
    SetTrayStatus(window_.Handle(), TrayStatus());
}

const wchar_t* App::TrayStatus() const {
    if (!strobeWanted_) return L"strobe off";
    if (resting_) return L"session rest";
    return focusPaused_ ? L"paused, game not in front" : L"strobe on";
}

void App::OnTrayMenu() {
    if (importing_) return;
    const TrayChoice choice = ShowTrayMenu(trayOwner_, strobeWanted_);
    if (quit_) return;
    if (choice == TrayChoice::OpenMenu) OpenMenu();
    if (choice == TrayChoice::ToggleStrobe) ToggleStrobe();
    if (choice == TrayChoice::Quit) Quit();
}

void App::ToggleStrobe() {
    if (sessionActive_) {
        // Any stop ends the session, including one in a rest where the worker is idle.
        strobeWanted_ = false;
        EndSession();
        return;
    }
    SetStrobeWanted(!strobeWanted_);
}

void App::SetStrobeWanted(bool wanted) {
    if (wanted && !strobeWanted_ && IsProcessRunning({L"faceitclient.exe", L"faceitservice.exe"})) {
        ShowDesktopNotice(window_.Handle(), L"Stroboverlay",
                          L"FACEIT is running, so the overlay may not show.");
    }
    strobeWanted_ = wanted;
    SyncRunning();
}

// The one place that sets durations, so a slider, a monitor change or a profile load
// can't stomp a running ramp.
void App::ApplyDurations() {
    if (!sessionActive_) {
        worker_.SetDurations(StrobeDurations(settings_.strobe, monitor_.refreshHz));
        return;
    }
    StrobeSettings stepped = settings_.strobe;
    stepped.timing = sessionState_.timing;
    worker_.SetDurations(StrobeDurations(stepped, monitor_.refreshHz));
}

void App::StartSession() {
    if (sessionActive_) return;
    sessionPlan_ = settings_.strobe.session;
    ClampSession(sessionPlan_);
    sessionBase_ = settings_.strobe.timing;
    sessionElapsed_ = 0.0;
    sessionLastTick_ = GetTickCount64();
    sessionState_ = EvaluateSession(sessionPlan_, sessionBase_, 0.0);
    sessionActive_ = true;
    resting_ = !sessionState_.strobing;
    ApplyDurations();
    SetTimer(window_.Handle(), kSessionTimer, kSessionTickMs, nullptr);
    SetStrobeWanted(true);
}

void App::EndSession() {
    if (!sessionActive_) return;
    KillTimer(window_.Handle(), kSessionTimer);
    // The strobe stays as it is right now, so one that is resting stays off.
    if (resting_) strobeWanted_ = false;
    sessionActive_ = false;
    resting_ = false;
    ApplyDurations();
    SyncRunning();
}

void App::SessionTick() {
    if (!sessionActive_) return;
    // Time paused on focus loss doesn't count, so only add it while running freely.
    const ULONGLONG now = GetTickCount64();
    if (!focusPaused_) sessionElapsed_ += (now - sessionLastTick_) / 1000.0;
    sessionLastTick_ = now;

    const SessionState next = EvaluateSession(sessionPlan_, sessionBase_, sessionElapsed_);
    if (next.finished) {
        strobeWanted_ = false;
        EndSession();
        ShowDesktopNotice(window_.Handle(), L"Stroboverlay", L"Session finished. Strobe stopped.");
        return;
    }
    const bool stepChanged = next.step != sessionState_.step;
    sessionState_ = next;
    if (stepChanged) ApplyDurations();
    if (resting_ == next.strobing) {
        resting_ = !next.strobing;
        SyncRunning();
    }
}

void App::OpenMenu() {
    if (menuOpen_) return;
    previousForeground_ = GameWindow();
    menuOpen_ = true;
    RefreshAssets();
    // A missing image or mask put back on disk shows up the next time the menu opens.
    if (!warning_.empty()) Recompose();
    DrawMenuFrame();
    window_.SetMenuInteractive(true);
    UpdateVisibility();
    renderer_.ShowMenuLayer(true);
    SetForegroundWindow(window_.Handle());
}

void App::CloseMenu() {
    if (!menuOpen_) return;
    EndCapture();
    // With no hotkey left to get back, the menu is the only way to stop the strobe.
    if (!canReopenMenu_) return;
    menuOpen_ = false;
    test_.reset();
    renderer_.ShowMenuLayer(false);
    window_.SetMenuInteractive(false);
    UpdateVisibility();
    // Whatever was clicked last while the menu was open, else what was in front when it opened.
    HWND back = (lastExternal_ && IsWindow(lastExternal_)) ? lastExternal_ : previousForeground_;
    if (back && IsWindow(back)) SetForegroundWindow(back);
    Save();
}

void App::DrawMenuFrame() {
    if (renderer_.DeviceLost() && !RecoverDevice()) return;
    UpdateTest();
    MenuContext ctx;
    ctx.settings = &settings_;
    ctx.running = strobeWanted_;
    ctx.sessionActive = sessionActive_;
    ctx.sessionResting = resting_;
    ctx.sessionStep = sessionState_.step;
    ctx.sessionSteps = sessionPlan_.steps;
    ctx.sessionSecondsLeft = sessionState_.secondsLeft;
    ctx.monitors = monitors_;
    ctx.dpiScale = MenuScaleForDpi(GetDpiForWindow(window_.Handle()));
    ctx.detectedHz = monitor_.refreshHz;
    ctx.activeMonitor = monitor_.device;
    ctx.images = images_;
    ctx.masks = masks_;
    ctx.profiles = profiles_;
    for (const std::wstring* text : {&warning_, &displayWarning_, &hotkeyWarning_, &fileWarning_}) {
        if (text->empty()) continue;
        if (!ctx.warning.empty()) ctx.warning += L" ";
        ctx.warning += *text;
    }
    ctx.progress = &progress_;
    ctx.capturingHotkey = capturing_;
    ctx.hotkeyNote = hotkeyNote_;
    ctx.thumbnail = [this](const std::wstring& file) -> void* { return assets_.Thumbnail(file); };

    const StrobeSettings before = settings_.strobe;
    const bool pauseBefore = settings_.pauseOnFocusLoss;
    MenuActions actions = menu_.Frame(ctx);
    if (settings_.pauseOnFocusLoss != pauseBefore) SyncRunning();
    if (actions.importImage) {
        ImportInto(L"images", settings_.strobe.imageFile);
        actions.strobeSettingsChanged = true;
    }
    if (actions.importMask) {
        ImportInto(L"masks", settings_.strobe.maskFile);
        actions.strobeSettingsChanged = true;
    }
    if (actions.strobeSettingsChanged) {
        ApplyDurations();
        if (NeedsRecompose(before, settings_.strobe)) Recompose();
    }
    HandleProfiles(actions);
    if (actions.progress.startTest) StartTest();
    if (actions.progress.cancelTest) test_.reset();
    if (!actions.selectMonitor.empty()) {
        settings_.monitor = actions.selectMonitor;
        RefreshMonitors();
    }
    if (actions.cancelCapture) {
        hotkeyNote_.clear();
        EndCapture();
    }
    if (actions.captureHotkey >= 0) StartCapture(actions.captureHotkey);
    if (actions.resetHotkeys) ResetHotkeys();
    if (actions.toggleStrobe) ToggleStrobe();
    if (actions.startSession) StartSession();
    if (actions.closeMenu) CloseMenu();
    if (actions.quit) Quit();
}

void App::StartTest() {
    // Never start or stop the strobe from here: with it running, the test stays off.
    if (strobeWanted_ || test_ || !menuOpen_) return;
    LARGE_INTEGER seed;
    QueryPerformanceCounter(&seed);
    test_ = std::make_unique<AnticipationTest>(static_cast<uint32_t>(seed.QuadPart));
    test_->Start(TestNow());
    progress_.newBest = false;
}

void App::UpdateTest() {
    progress_.testRunning = false;
    if (!test_) return;
    const double now = TestNow();
    test_->Update(now);
    if (test_->Finished()) {
        FinishTest();
        return;
    }
    progress_.testRunning = true;
    progress_.testView = test_->View(now);
}

void App::FinishTest() {
    const ScoreRow row = MakeScoreRow(FormatLocalSeconds(NowLocalSeconds()), test_->Score(),
                                      monitor_.refreshHz);
    progress_.newBest = IsNewBest(progress_.scores, row);
    const std::wstring path = exeDir_ + L"stats\\test_scores.csv";
    fileWarning_ = AppendScore(path, row) ? L"" : L"Couldn't save the score to stats\\test_scores.csv.";
    progress_.scores = LoadScores(path);
    test_.reset();
}

void App::ApplyMonitor() {
    const RECT& rc = monitor_.rect;
    menu_.ReleaseTargets();
    window_.Place(rc);
    // A failed resize keeps the old size, so rebuild the device at the new one instead.
    if (!renderer_.Resize(rc.right - rc.left, rc.bottom - rc.top) && !RecoverDevice()) return;
    Recompose();
    ApplyDurations();
    menu_.SetDpiScale(MenuScaleForDpi(GetDpiForWindow(window_.Handle())));
}

void App::RefreshMonitors() {
    std::vector<MonitorInfo> monitors = EnumerateMonitors();
    if (monitors.empty()) return;
    monitors_ = std::move(monitors);

    MonitorInfo next = PickMonitor(monitors_, settings_.monitor);
    const bool missing = !settings_.monitor.empty() && next.device != settings_.monitor;
    displayWarning_ = missing ? L"Saved monitor isn't connected, using the primary." : L"";

    const RECT& a = monitor_.rect;
    const RECT& b = next.rect;
    const bool moved = next.device != monitor_.device || a.left != b.left || a.top != b.top ||
                       a.right != b.right || a.bottom != b.bottom;
    monitor_ = next;
    if (moved) {
        ApplyMonitor();
    } else {
        ApplyDurations();
    }
}

bool App::RecoverDevice() {
    worker_.SetRunning(false);
    DwmFlush();
    menu_.ReleaseTargets();
    menu_.Shutdown();
    renderer_.Reset();

    const RECT& rc = monitor_.rect;
    const bool ok = renderer_.Init(window_.Handle(), rc.right - rc.left, rc.bottom - rc.top) &&
                    menu_.Init(window_.Handle(), &renderer_,
                               MenuScaleForDpi(GetDpiForWindow(window_.Handle())));
    if (!ok) {
        ShowDesktopNotice(window_.Handle(), L"Stroboverlay",
                          L"The graphics device failed, so the strobe has stopped.");
        Quit();
        return false;
    }
    assets_.Init(exeDir_, renderer_.Device());
    Recompose();
    if (menuOpen_) renderer_.ShowMenuLayer(true);
    SyncRunning();
    return true;
}

void App::Quit() {
    // Stop now rather than on the way out: a modal dialog may be holding the loop.
    strobeWanted_ = false;
    focusPaused_ = false;
    EndSession();
    worker_.SetRunning(false);
    test_.reset();
    window_.SetVisible(false);
    quit_ = true;
    PostQuitMessage(0);
}

void App::HandleHotkey(WPARAM id) {
    if (id == HotkeyId(HotkeyAction::ToggleStrobe)) ToggleStrobe();
    if (id == HotkeyId(HotkeyAction::Panic)) Quit();
    if (id == HotkeyId(HotkeyAction::PreviousProfile) && !importing_) StepToProfile(-1);
    if (id == HotkeyId(HotkeyAction::NextProfile) && !importing_) StepToProfile(1);
    if (id == HotkeyId(HotkeyAction::ShowMenu) && !importing_) {
        if (menuOpen_) {
            CloseMenu();
        } else {
            OpenMenu();
        }
    }
}

bool App::HandleWindowMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    if (msg == taskbarCreated_ && msg != 0) {
        // Explorer restarted and dropped every tray icon.
        AddTrayIcon(window_.Handle(), TrayStatus());
        return true;
    }
    switch (msg) {
        case WM_HOTKEY:
            HandleHotkey(wp);
            return true;
        case WM_CHAR:
        case WM_SYSCHAR:
            // The press that set a hotkey must not also type into the menu or ring the bell.
            if (capturing_ >= 0) {
                result = 0;
                return true;
            }
            return menu_.HandleMessage(window_.Handle(), msg, wp, lp, result);
        case WM_CLOSE:
            Quit();
            return true;
        case WM_LBUTTONDOWN:
            if (test_) test_->Click(TestNow());
            return menu_.HandleMessage(window_.Handle(), msg, wp, lp, result);
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (capturing_ >= 0) {
                OnCaptureKey(static_cast<UINT>(wp));
                result = 0;
                return true;
            }
            if (msg == WM_SYSKEYDOWN) return menu_.HandleMessage(window_.Handle(), msg, wp, lp, result);
            // Bit 30 is set on auto-repeat, which isn't a new press.
            if (test_ && wp == VK_SPACE && !(lp & (1 << 30))) test_->Click(TestNow());
            return menu_.HandleMessage(window_.Handle(), msg, wp, lp, result);
        case WM_TIMER:
            if (wp == kSessionTimer) {
                if (!quit_) SessionTick();
            } else if (!quit_ && renderer_.DeviceLost()) {
                RecoverDevice();
            }
            return true;
        case kOpenMenuMessage:
            OpenMenu();
            return true;
        case WM_DISPLAYCHANGE:
            RefreshMonitors();
            return true;
        case WM_DPICHANGED:
            menu_.SetDpiScale(MenuScaleForDpi(HIWORD(wp)));
            return true;
        case kNoticeMessage:
            if (LOWORD(lp) == NIN_SELECT || LOWORD(lp) == NIN_KEYSELECT) OpenMenu();
            if (LOWORD(lp) == WM_CONTEXTMENU) OnTrayMenu();
            return true;
        default:
            return menu_.HandleMessage(window_.Handle(), msg, wp, lp, result);
    }
}

void App::Recompose() {
    const RECT& rc = monitor_.rect;
    renderer_.SetStrobeBitmap(
        assets_.BuildStrobe(settings_.strobe, rc.right - rc.left, rc.bottom - rc.top, warning_));
}

void App::RefreshAssets() {
    images_ = assets_.List(L"images");
    masks_ = assets_.List(L"masks");
    profiles_ = ListProfiles(exeDir_ + L"profiles\\");
}

std::wstring App::ProfilePath(const std::wstring& name) const {
    return exeDir_ + L"profiles\\" + name + L".ini";
}

void App::HandleProfiles(const MenuActions& actions) {
    if (!actions.saveProfile.empty()) {
        CreateDirectoryW((exeDir_ + L"profiles").c_str(), nullptr);
        SaveProfile(ProfilePath(actions.saveProfile), settings_.strobe);
        fileWarning_ = GetFileAttributesW(ProfilePath(actions.saveProfile).c_str()) == INVALID_FILE_ATTRIBUTES
                           ? L"Couldn't save the profile " + actions.saveProfile + L"."
                           : L"";
        settings_.currentProfile = actions.saveProfile;
        RefreshAssets();
    }
    if (!actions.deleteProfile.empty()) {
        DeleteFileW(ProfilePath(actions.deleteProfile).c_str());
        if (settings_.currentProfile == actions.deleteProfile) settings_.currentProfile.clear();
        RefreshAssets();
    }
    if (!actions.loadProfile.empty()) LoadProfileByName(actions.loadProfile);
}

void App::LoadProfileByName(const std::wstring& name) {
    // A profile replaces the plan too, so a running session ends. The strobe stays as it is.
    EndSession();
    settings_.strobe = LoadProfile(ProfilePath(name), StrobeSettings{});
    settings_.currentProfile = name;
    ClampTiming(settings_.strobe.timing);
    ApplyDurations();
    Recompose();
}

void App::ImportInto(const wchar_t* subdir, std::wstring& target) {
    std::wstring relative, error;
    importing_ = true;
    const bool imported = assets_.Import(window_.Handle(), subdir, relative, error);
    importing_ = false;
    if (imported || !error.empty()) fileWarning_ = error;
    if (imported) {
        target = relative;
        RefreshAssets();
    }
}

void App::HandleMessage(const MSG& msg) {
    if (msg.message == WM_QUIT) {
        quit_ = true;
    } else {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

int App::Run() {
    MSG msg;
    while (!quit_) {
        if (!menuOpen_) {
            if (GetMessageW(&msg, nullptr, 0, 0) <= 0) break;
            HandleMessage(msg);
            continue;
        }
        while (!quit_ && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) HandleMessage(msg);
        if (quit_ || !menuOpen_) continue;
        DrawMenuFrame();
        // About 60 fps is plenty for the menu, and input wakes it early.
        // A test must not sleep: the frame's own vsync wait paces it, and sleeping here would
        // round every click time to the sleep.
        if (!test_) MsgWaitForMultipleObjects(0, nullptr, FALSE, kMenuFrameMs, QS_ALLINPUT);
    }
    return 0;
}

void App::Save() {
    SaveAppSettings(exeDir_ + L"config.ini", settings_);
}

void App::Shutdown() {
    worker_.Stop();
    if (foregroundHook_) UnhookWinEvent(foregroundHook_);
    foregroundHook_ = nullptr;
    g_app = nullptr;
    test_.reset();
    Save();
    UnregisterHotkeys();
    menu_.Shutdown();
    RemoveTrayIcon(window_.Handle());
    if (trayOwner_) DestroyWindow(trayOwner_);
    window_.Destroy();
}

}  // namespace

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // A second overlay would strobe with no hotkeys able to reach it.
    HANDLE instanceLock = CreateMutexW(nullptr, TRUE, L"Local\\stroboverlay_single_instance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND running = FindWindowW(L"StrobeOverlayClass", nullptr);
        if (running) {
            AllowSetForegroundWindow(ASFW_ANY);
            PostMessageW(running, kOpenMenuMessage, 0, 0);
        }
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    App app;
    if (!app.Init(instance)) {
        MessageBoxW(nullptr, L"Couldn't start the overlay.", L"Stroboverlay", MB_OK | MB_ICONERROR);
        return 1;
    }
    int code = app.Run();
    app.Shutdown();
    CoUninitialize();
    if (instanceLock) CloseHandle(instanceLock);
    return code;
}
