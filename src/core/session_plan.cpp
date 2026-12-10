#include "core/session_plan.h"

#include <algorithm>
#include <cmath>

void ClampSession(SessionPlan& p) {
    p.minutes = std::clamp(p.minutes, 1, 600);
    p.steps = std::clamp(p.steps, 1, 100);
    p.workSeconds = std::clamp(p.workSeconds, 1, 3600);
    p.restSeconds = std::clamp(p.restSeconds, 0, 3600);
    for (double* v : {&p.strobeFrom, &p.strobeTo, &p.visibleFrom, &p.visibleTo}) {
        *v = std::isfinite(*v) ? std::clamp(*v, 0.0, 99999.0) : 0.0;
    }
}

SessionState EvaluateSession(const SessionPlan& input, const TimingSettings& base,
                             double elapsedSeconds) {
    SessionPlan plan = input;
    ClampSession(plan);
    const double total = plan.minutes * 60.0;
    const double elapsed = std::isfinite(elapsedSeconds) ? std::max(elapsedSeconds, 0.0) : 0.0;

    SessionState s;
    s.finished = elapsed >= total;
    s.secondsLeft = std::max(total - elapsed, 0.0);
    s.step = s.finished ? plan.steps - 1
                        : std::min(plan.steps - 1, static_cast<int>(elapsed * plan.steps / total));

    if (plan.restSeconds == 0) {
        s.strobing = true;
    } else {
        s.strobing = std::fmod(elapsed, plan.workSeconds + plan.restSeconds) < plan.workSeconds;
    }
    if (s.finished) s.strobing = false;

    s.timing = base;
    if (plan.ramp) {
        const double t = plan.steps > 1 ? s.step / (plan.steps - 1.0) : 0.0;
        const double strobe = plan.strobeFrom + (plan.strobeTo - plan.strobeFrom) * t;
        const double visible = plan.visibleFrom + (plan.visibleTo - plan.visibleFrom) * t;
        if (base.mode == TimingMode::Ms) {
            s.timing.onMs = strobe;
            s.timing.offMs = visible;
        } else {
            s.timing.onFrames = static_cast<int>(std::lround(strobe));
            s.timing.offFrames = static_cast<int>(std::lround(visible));
        }
    }
    return s;
}
