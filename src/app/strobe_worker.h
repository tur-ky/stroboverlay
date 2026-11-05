#pragma once
#include <windows.h>

#include <cstdio>
#include <functional>
#include <string>

#include "core/strobe_clock.h"

// Runs the strobe and visible phases on its own thread, flip to flip on absolute deadlines,
// with a stall watchdog and a drift CSV in logDir.
class StrobeWorker {
public:
    using Flip = std::function<void(bool show)>;

    bool Start(Flip flip, std::wstring logDir);
    void SetDurations(Durations durations);
    void SetRunning(bool running);
    bool Running() const;
    void Stop();

private:
    static DWORD WINAPI ThreadMain(LPVOID self);
    void Run();
    enum class WaitResult { Reached, Stopped, Quit };
    // Waits for an absolute deadline (ms on the QPC clock). New durations wait for the next phase.
    // Stopped means running went false. With useClock it ends on a compositor tick near the
    // deadline, after sleeping on the timer until a few ms before it.
    WaitResult WaitUntil(HANDLE timer, double deadlineMs, bool useClock, double frameMs);
    double NowMs() const;
    void Snapshot(bool& running, Durations& durations);
    void OpenLog();
    void CloseLog();
    void LogPhase(const wchar_t* phase, double expectedMs, double actualMs, long long qpc,
                  bool stalled);

    Flip flip_;
    std::wstring logDir_;
    HANDLE thread_ = nullptr;
    HANDLE stopEvent_ = nullptr;
    HANDLE updateEvent_ = nullptr;
    mutable CRITICAL_SECTION lock_;
    bool lockReady_ = false;
    bool running_ = false;
    Durations durations_{0.0, 0.0};
    FILE* log_ = nullptr;
    long long seq_ = 0;
    double qpcToMs_ = 0.0;
    // Windows 11 only, so it is looked up at run time. Null when missing or once it stops ticking.
    DWORD(WINAPI* clockWait_)(UINT count, const HANDLE* handles, DWORD timeoutMs) = nullptr;
    double tickMs_ = 0.0;  // Measured gap between compositor ticks.
};
