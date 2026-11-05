#pragma once
#include "core/strobe_clock.h"

// A timed session: an optional ramp of Strobe and Game visible, and optional rest breaks.
// Ramp values are in the timing mode's units (ms or frames).
struct SessionPlan {
    bool ramp = false;
    int minutes = 10;  // Wall time, rest included.
    int steps = 8;
    double strobeFrom = 100, strobeTo = 100;
    double visibleFrom = 100, visibleTo = 100;
    int workSeconds = 180;
    int restSeconds = 0;  // 0 means no breaks.
};

struct SessionState {
    bool strobing = false;  // False during a rest and once finished.
    bool finished = false;
    int step = 0;           // Zero based.
    TimingSettings timing;  // What to strobe with this step.
    double secondsLeft = 0;
};

// Keeps a plan inside what the ini file reads back.
void ClampSession(SessionPlan& plan);

// What should be happening `elapsedSeconds` into the session. `base` supplies the mode and
// whatever the ramp leaves alone.
SessionState EvaluateSession(const SessionPlan& plan, const TimingSettings& base,
                             double elapsedSeconds);
