#pragma once

enum class TimingMode { Ms, Frames };

struct TimingSettings {
    TimingMode mode = TimingMode::Frames;
    double onMs = 100, offMs = 100;
    int onFrames = 100, offFrames = 100;
    double refreshHz = 400;
};

// Strobe is the time the overlay is drawn, visible the time the game shows through.
struct Durations {
    double strobeMs;
    double visibleMs;
    double frameMs = 0;  // One frame in frames mode, 0 in ms mode.
};

Durations ResolveDurations(const TimingSettings& t);
bool HasPhases(const Durations& d);

// When the next flip is due. Absolute, so timer error never adds up, but a deadline that is
// already more than one phase behind means a stall: restart from now instead of catching up
// with a burst of quick flips.
double NextDeadline(double previousDeadlineMs, double durationMs, double nowMs);
