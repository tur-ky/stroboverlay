#include "core/strobe_clock.h"

#include <algorithm>
#include <cmath>

// A shorter phase would round to a zero timer wait and spin the worker thread.
static const double kMinPhaseMs = 0.1;

static double Sanitize(double ms) {
    if (!std::isfinite(ms) || ms <= 0.0) return 0.0;
    return ms < kMinPhaseMs ? kMinPhaseMs : ms;
}

Durations ResolveDurations(const TimingSettings& t) {
    const double jitter = std::isfinite(t.jitterPct) ? std::clamp(t.jitterPct, 0.0, 90.0) : 0.0;
    if (t.mode == TimingMode::Ms) {
        return {Sanitize(t.onMs), Sanitize(t.offMs), 0.0, jitter};
    }
    const double frameMs = (t.refreshHz > 0.0) ? 1000.0 / t.refreshHz : 2.5;
    return {Sanitize(t.onFrames * frameMs), Sanitize(t.offFrames * frameMs), frameMs, jitter};
}

bool HasPhases(const Durations& d) {
    return d.strobeMs > 0.0 || d.visibleMs > 0.0;
}

double ApplyJitter(double ms, double jitterPct, double unit01, double frameMs) {
    if (!(ms > 0.0) || !(jitterPct > 0.0)) return ms;
    const double unit = std::isfinite(unit01) ? std::clamp(unit01, 0.0, 1.0) : 0.5;
    const double scaled = ms * (1.0 + jitterPct / 100.0 * (2.0 * unit - 1.0));
    if (frameMs > 0.0) return std::max(1.0, std::round(scaled / frameMs)) * frameMs;
    return std::max(scaled, kMinPhaseMs);
}

double NextDeadline(double previousDeadlineMs, double durationMs, double nowMs) {
    const double deadline = previousDeadlineMs + durationMs;
    if (nowMs - deadline > durationMs) return nowMs + durationMs;
    return deadline;
}

FlashRate ComputeFlashRate(const Durations& d) {
    FlashRate r;
    if (!(d.strobeMs > 0.0)) return r;
    if (!(d.visibleMs > 0.0)) {
        r.kind = FlashRate::Kind::Solid;
        r.dutyPct = 100.0;
        return r;
    }
    const double cycle = d.strobeMs + d.visibleMs;
    r.kind = FlashRate::Kind::Pulsing;
    r.hz = 1000.0 / cycle;
    r.dutyPct = d.strobeMs / cycle * 100.0;
    return r;
}
