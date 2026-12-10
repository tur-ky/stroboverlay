#include "app/strobe_worker.h"

#include <dwmapi.h>

#include <algorithm>
#include <random>

#include "version.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

static const double kWatchdogMs = 250.0;
// Sleep on the timer until this long before a deadline, then follow compositor ticks.
static const double kClockLeadMs = 4.0;
static const DWORD kClockTimeoutMs = 50;

bool StrobeWorker::Start(Flip flip, std::wstring logDir) {
    flip_ = std::move(flip);
    logDir_ = std::move(logDir);
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    qpcToMs_ = 1000.0 / static_cast<double>(freq.QuadPart);

    InitializeCriticalSection(&lock_);
    lockReady_ = true;
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    updateEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!stopEvent_ || !updateEvent_) return false;
    thread_ = CreateThread(nullptr, 0, ThreadMain, this, 0, nullptr);
    return thread_ != nullptr;
}

void StrobeWorker::SetDurations(Durations durations) {
    EnterCriticalSection(&lock_);
    durations_ = durations;
    LeaveCriticalSection(&lock_);
    SetEvent(updateEvent_);
}

void StrobeWorker::SetRunning(bool running) {
    EnterCriticalSection(&lock_);
    running_ = running;
    LeaveCriticalSection(&lock_);
    SetEvent(updateEvent_);
}

bool StrobeWorker::Running() const {
    EnterCriticalSection(&lock_);
    bool running = running_;
    LeaveCriticalSection(&lock_);
    return running;
}

void StrobeWorker::Stop() {
    if (thread_) {
        SetEvent(stopEvent_);
        WaitForSingleObject(thread_, INFINITE);
        CloseHandle(thread_);
        thread_ = nullptr;
    }
    if (stopEvent_) CloseHandle(stopEvent_);
    if (updateEvent_) CloseHandle(updateEvent_);
    stopEvent_ = updateEvent_ = nullptr;
    if (lockReady_) DeleteCriticalSection(&lock_);
    lockReady_ = false;
}

DWORD WINAPI StrobeWorker::ThreadMain(LPVOID self) {
    static_cast<StrobeWorker*>(self)->Run();
    return 0;
}

void StrobeWorker::Snapshot(bool& running, Durations& durations) {
    EnterCriticalSection(&lock_);
    running = running_;
    durations = durations_;
    LeaveCriticalSection(&lock_);
}

double StrobeWorker::NowMs() const {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart * qpcToMs_;
}

StrobeWorker::WaitResult StrobeWorker::WaitUntil(HANDLE timer, double deadlineMs, bool useClock,
                                                 double frameMs) {
    double lastTick = 0.0;
    while (true) {
        const double remaining = deadlineMs - NowMs();
        if (remaining <= 0.0) return WaitResult::Reached;

        if (!useClock || !clockWait_ || remaining > kClockLeadMs) {
            // Sleep on the timer; with the clock, only until a few ms before the deadline.
            const double sleepMs = (useClock && clockWait_) ? remaining - kClockLeadMs : remaining;
            LARGE_INTEGER due{};
            due.QuadPart = -std::max<LONGLONG>(1, static_cast<LONGLONG>(sleepMs * 10000.0));
            SetWaitableTimerEx(timer, &due, 0, nullptr, nullptr, nullptr, 0);
            lastTick = 0.0;
            HANDLE handles[3] = {stopEvent_, updateEvent_, timer};
            DWORD r = WaitForMultipleObjects(3, handles, FALSE, INFINITE);
            if (r == WAIT_OBJECT_0 + 1) {
                if (!Running()) return WaitResult::Stopped;
            } else if (r != WAIT_OBJECT_0 + 2) {
                return WaitResult::Quit;
            }
            continue;
        }

        HANDLE handles[2] = {stopEvent_, updateEvent_};
        DWORD r = clockWait_(2, handles, kClockTimeoutMs);
        const double now = NowMs();
        if (r == WAIT_OBJECT_0) return WaitResult::Quit;
        if (r == WAIT_OBJECT_0 + 1) {
            if (!Running()) return WaitResult::Stopped;
            continue;
        }
        if (r != WAIT_OBJECT_0 + 2) {
            clockWait_ = nullptr;  // Timed out or failed: no ticks, so use the timer from here on.
            continue;
        }
        // The tick rate may not be the chosen monitor's, so measure it rather than trust frameMs.
        if (lastTick > 0.0) {
            const double gap = now - lastTick;
            if (gap > 0.5 && gap < kClockTimeoutMs) {
                tickMs_ = tickMs_ > 0.0 ? tickMs_ * 0.8 + gap * 0.2 : gap;
            }
        }
        lastTick = now;
        const double tick = tickMs_ > 0.0 ? tickMs_ : frameMs;
        if (now >= deadlineMs - tick * 0.5) return WaitResult::Reached;
    }
}

void StrobeWorker::Run() {
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                          TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    if (!timer) return;

    HMODULE dcomp = LoadLibraryW(L"dcomp.dll");
    if (dcomp) {
        clockWait_ = reinterpret_cast<decltype(clockWait_)>(
            GetProcAddress(dcomp, "DCompositionWaitForCompositorClock"));
    }
    std::mt19937 rng{std::random_device{}()};
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    bool shown = false;
    // DwmFlush is the rate limit on the timer path. Ticks limit it on the clock path.
    const auto show = [&](bool want, bool flush) {
        if (want == shown) return;
        flip_(want);
        if (flush) DwmFlush();
        shown = want;
    };

    bool anchored = false;  // Whether deadline is the start of the current phase.
    double deadline = 0.0;
    struct {
        bool valid = false;
        const wchar_t* name = L"";
        double expectedMs = 0.0, startMs = 0.0;
    } prev;

    const auto runPhase = [&](bool strobing, const Durations& d, double baseMs,
                              const wchar_t* name) -> bool {
        const double ms = ApplyJitter(baseMs, d.jitterPct, unit(rng), d.frameMs);
        const bool useClock = d.frameMs > 0.0 && clockWait_;

        // Stamp before the flip, so a phase is measured flip to flip.
        LARGE_INTEGER startQpc;
        QueryPerformanceCounter(&startQpc);
        const double start = startQpc.QuadPart * qpcToMs_;
        // Waking this late means the thread was stalled. Show the game and start over from now,
        // never catch up with a burst of flips.
        const bool stalled = anchored && (start - deadline) > kWatchdogMs;
        if (stalled) {
            show(false, true);
            anchored = false;
        } else {
            show(strobing, !useClock);
        }
        if (prev.valid) {
            LogPhase(prev.name, prev.expectedMs, start - prev.startMs, startQpc.QuadPart, stalled);
        }
        prev.valid = true;
        prev.name = name;
        prev.expectedMs = ms;
        prev.startMs = start;

        deadline = anchored ? NextDeadline(deadline, ms, NowMs()) : start + ms;
        anchored = true;

        WaitResult r = WaitUntil(timer, deadline, useClock, d.frameMs);
        if (r == WaitResult::Quit) return false;
        if (r == WaitResult::Stopped) anchored = prev.valid = false;
        return true;
    };

    while (true) {
        bool running;
        Durations d;
        Snapshot(running, d);

        if (!running || !HasPhases(d)) {
            show(false, true);
            anchored = prev.valid = false;
            CancelWaitableTimer(timer);
            HANDLE idle[2] = {stopEvent_, updateEvent_};
            if (WaitForMultipleObjects(2, idle, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) break;
            continue;
        }

        OpenLog();
        if (d.strobeMs > 0.0 && !runPhase(true, d, d.strobeMs, L"strobe")) break;
        Snapshot(running, d);
        if (running && d.visibleMs > 0.0 && !runPhase(false, d, d.visibleMs, L"visible")) break;
    }

    show(false, true);
    CancelWaitableTimer(timer);
    CloseHandle(timer);
    clockWait_ = nullptr;
    if (dcomp) FreeLibrary(dcomp);
    CloseLog();
}

void StrobeWorker::OpenLog() {
    if (log_) return;
    CreateDirectoryW(logDir_.c_str(), nullptr);
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t name[64];
    swprintf_s(name, L"drift_%04u%02u%02u_%02u%02u%02u.csv", st.wYear, st.wMonth, st.wDay, st.wHour,
               st.wMinute, st.wSecond);
    _wfopen_s(&log_, (logDir_ + name).c_str(), L"w, ccs=UTF-8");
    if (!log_) return;
    fwprintf(log_, L"build_id,%s\n", BUILD_ID_W);
    fwprintf(log_, L"seq,phase,expected_ms,actual_ms,drift_ms,qpc,notes\n");
}

void StrobeWorker::CloseLog() {
    if (log_) fclose(log_);
    log_ = nullptr;
}

void StrobeWorker::LogPhase(const wchar_t* phase, double expectedMs, double actualMs, long long qpc,
                            bool stalled) {
    if (!log_) return;
    ++seq_;
    fwprintf(log_, L"%lld,%s,%.3f,%.3f,%.3f,%lld,%s\n", seq_, phase, expectedMs, actualMs,
             actualMs - expectedMs, qpc, stalled ? L"STALL" : L"");
    if (seq_ % 64 == 0) fflush(log_);
}
