#include "core/strobe_clock.h"
#include "test.h"

TEST(frames_use_refresh_rate) {
    TimingSettings t;
    t.mode = TimingMode::Frames;
    t.onFrames = 100;
    t.offFrames = 50;
    t.refreshHz = 400;
    Durations d = ResolveDurations(t);
    CHECK_NEAR(d.strobeMs, 250.0, 1e-9);
    CHECK_NEAR(d.visibleMs, 125.0, 1e-9);
}

TEST(ms_mode_uses_values_directly) {
    TimingSettings t;
    t.mode = TimingMode::Ms;
    t.onMs = 33;
    t.offMs = 7.5;
    Durations d = ResolveDurations(t);
    CHECK_NEAR(d.strobeMs, 33.0, 1e-9);
    CHECK_NEAR(d.visibleMs, 7.5, 1e-9);
}

TEST(non_positive_refresh_falls_back_to_2_5ms_frame) {
    TimingSettings t;
    t.mode = TimingMode::Frames;
    t.onFrames = 2;
    t.offFrames = 2;
    t.refreshHz = 0;
    CHECK_NEAR(ResolveDurations(t).strobeMs, 5.0, 1e-9);
}

TEST(negative_and_nan_clamp_to_zero) {
    TimingSettings t;
    t.mode = TimingMode::Ms;
    t.onMs = -5;
    t.offMs = NAN;
    Durations d = ResolveDurations(t);
    CHECK(d.strobeMs == 0.0);
    CHECK(d.visibleMs == 0.0);
}

TEST(both_zero_has_no_phases) {
    CHECK(!HasPhases({0.0, 0.0}));
    CHECK(HasPhases({0.0, 5.0}));
    CHECK(HasPhases({5.0, 0.0}));
}

TEST(tiny_durations_get_a_floor) {
    TimingSettings t;
    t.mode = TimingMode::Ms;
    t.onMs = 0.00001;
    t.offMs = 0.0;
    Durations d = ResolveDurations(t);
    CHECK_NEAR(d.strobeMs, 0.1, 1e-9);
    CHECK(d.visibleMs == 0.0);
}

TEST(resolve_carries_frame_length) {
    TimingSettings t;
    t.mode = TimingMode::Frames;
    t.refreshHz = 400;
    CHECK_NEAR(ResolveDurations(t).frameMs, 2.5, 1e-9);
    t.mode = TimingMode::Ms;
    CHECK(ResolveDurations(t).frameMs == 0.0);
}

TEST(deadline_adds_up_without_drift) {
    // The wake was 0.4 ms late, but the next deadline still counts from the last one.
    CHECK_NEAR(NextDeadline(1000.0, 10.0, 1010.4), 1010.0, 1e-9);
    CHECK_NEAR(NextDeadline(1010.0, 10.0, 1020.2), 1020.0, 1e-9);
}

TEST(deadline_restarts_from_now_after_a_stall_instead_of_bursting) {
    // 500 ms stall on a 10 ms phase: the old deadline is long gone.
    CHECK_NEAR(NextDeadline(1000.0, 10.0, 1500.0), 1510.0, 1e-9);
    // Within one phase length the deadline stands.
    CHECK_NEAR(NextDeadline(1000.0, 10.0, 1019.0), 1010.0, 1e-9);
    // Tiny phases behind by more than their own length also restart.
    CHECK_NEAR(NextDeadline(1000.0, 0.1, 1002.0), 1002.1, 1e-9);
}
