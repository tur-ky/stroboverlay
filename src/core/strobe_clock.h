#pragma once

enum class TimingMode { Ms, Frames };

struct TimingSettings {
    TimingMode mode = TimingMode::Frames;
    double onMs = 100, offMs = 100;
    int onFrames = 100, offFrames = 100;
    double refreshHz = 400;
    double jitterPct = 0;  // Random +/- share of each phase, 0 to 90.
};

// Strobe is the time the overlay is drawn, visible the time the game shows through.
struct Durations {
    double strobeMs;
    double visibleMs;
    double frameMs = 0;    // One frame in frames mode, 0 in ms mode.
    double jitterPct = 0;  // Applied by the worker to each phase as it starts.
};

Durations ResolveDurations(const TimingSettings& t);
bool HasPhases(const Durations& d);

// Random +/- jitterPct on one phase. unit01 is the random draw, so tests can fix it.
// Zero stays zero, frames mode keeps whole frames (at least 1), ms mode keeps the floor.
double ApplyJitter(double ms, double jitterPct, double unit01, double frameMs);

// When the next flip is due. Absolute, so timer error never adds up, but a deadline that is
// already more than one phase behind means a stall: restart from now instead of catching up
// with a burst of quick flips.
double NextDeadline(double previousDeadlineMs, double durationMs, double nowMs);

struct FlashRate {
    enum class Kind { Pulsing, Solid, NoStrobe };
    Kind kind = Kind::NoStrobe;
    double hz = 0;
    double dutyPct = 0;  // Strobe share of the cycle.
};

FlashRate ComputeFlashRate(const Durations& d);
