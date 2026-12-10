#include "core/levels.h"
#include "core/session_plan.h"
#include "core/settings.h"
#include "temp.h"
#include "test.h"

namespace {

TimingSettings MsBase() {
    TimingSettings t;
    t.mode = TimingMode::Ms;
    t.onMs = 100;
    t.offMs = 100;
    return t;
}

TimingSettings FramesBase() {
    TimingSettings t;
    t.mode = TimingMode::Frames;
    t.onFrames = 10;
    t.offFrames = 10;
    return t;
}

SessionPlan Ramp8() {
    SessionPlan p;
    p.ramp = true;
    p.minutes = 8;
    p.steps = 8;
    p.strobeFrom = 50;
    p.strobeTo = 400;
    p.visibleFrom = 100;
    p.visibleTo = 100;
    return p;
}

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

}  // namespace

TEST(ramp_steps_grow_strobe_in_ms) {
    const SessionPlan p = Ramp8();
    SessionState s = EvaluateSession(p, MsBase(), 0);
    CHECK(s.step == 0);
    CHECK(s.timing.onMs == 50.0);
    CHECK(s.timing.offMs == 100.0);
    s = EvaluateSession(p, MsBase(), 59.9);
    CHECK(s.step == 0);
    s = EvaluateSession(p, MsBase(), 60);  // Step boundary after one minute.
    CHECK(s.step == 1);
    CHECK_NEAR(s.timing.onMs, 100.0, 1e-9);
    s = EvaluateSession(p, MsBase(), 479);
    CHECK(s.step == 7);
    CHECK_NEAR(s.timing.onMs, 400.0, 1e-9);
}

TEST(ramp_can_shrink_visible) {
    SessionPlan p = Ramp8();
    p.strobeFrom = p.strobeTo = 100;
    p.visibleFrom = 200;
    p.visibleTo = 50;
    SessionState s = EvaluateSession(p, MsBase(), 479);
    CHECK_NEAR(s.timing.offMs, 50.0, 1e-9);
    CHECK_NEAR(s.timing.onMs, 100.0, 1e-9);
}

TEST(ramp_rounds_to_whole_frames) {
    SessionPlan p = Ramp8();
    p.strobeFrom = 1;
    p.strobeTo = 4;
    p.visibleFrom = p.visibleTo = 10;
    // Step 1 of 8: 1 + 3 / 7 = 1.43, which rounds to 1. Step 2: 1.86 rounds to 2.
    CHECK(EvaluateSession(p, FramesBase(), 60).timing.onFrames == 1);
    CHECK(EvaluateSession(p, FramesBase(), 120).timing.onFrames == 2);
    CHECK(EvaluateSession(p, FramesBase(), 479).timing.onFrames == 4);
    // Ms values stay as the base had them in frames mode.
    CHECK(EvaluateSession(p, FramesBase(), 0).timing.onMs == 100.0);
}

TEST(ramp_off_leaves_timing_alone) {
    SessionPlan p = Ramp8();
    p.ramp = false;
    SessionState s = EvaluateSession(p, MsBase(), 300);
    CHECK(s.timing.onMs == 100.0);
    CHECK(s.timing.offMs == 100.0);
}

TEST(single_step_uses_from_values) {
    SessionPlan p = Ramp8();
    p.steps = 1;
    SessionState s = EvaluateSession(p, MsBase(), 400);
    CHECK(s.step == 0);
    CHECK(s.timing.onMs == 50.0);
}

TEST(intervals_switch_on_and_off_at_boundaries) {
    SessionPlan p;
    p.minutes = 10;
    p.workSeconds = 180;
    p.restSeconds = 60;
    CHECK(EvaluateSession(p, MsBase(), 0).strobing);
    CHECK(EvaluateSession(p, MsBase(), 179.9).strobing);
    CHECK(!EvaluateSession(p, MsBase(), 180).strobing);
    CHECK(!EvaluateSession(p, MsBase(), 239.9).strobing);
    CHECK(EvaluateSession(p, MsBase(), 240).strobing);
    CHECK(!EvaluateSession(p, MsBase(), 420).strobing);
}

TEST(no_rest_means_no_intervals) {
    SessionPlan p;
    p.minutes = 5;
    p.workSeconds = 10;
    p.restSeconds = 0;
    CHECK(EvaluateSession(p, MsBase(), 10).strobing);
    CHECK(EvaluateSession(p, MsBase(), 299).strobing);
}

TEST(session_finishes_at_length_and_stops_strobing) {
    SessionPlan p = Ramp8();
    SessionState s = EvaluateSession(p, MsBase(), 479.9);
    CHECK(!s.finished);
    CHECK_NEAR(s.secondsLeft, 0.1, 1e-6);
    s = EvaluateSession(p, MsBase(), 480);
    CHECK(s.finished);
    CHECK(!s.strobing);
    CHECK(s.secondsLeft == 0.0);
    CHECK(s.step == 7);
    CHECK(EvaluateSession(p, MsBase(), 5000).finished);
}

TEST(rest_counts_toward_length) {
    SessionPlan p;
    p.minutes = 2;
    p.workSeconds = 60;
    p.restSeconds = 60;
    CHECK(!EvaluateSession(p, MsBase(), 119).finished);
    CHECK(!EvaluateSession(p, MsBase(), 119).strobing);
    CHECK(EvaluateSession(p, MsBase(), 120).finished);
}

TEST(bad_plan_values_are_clamped) {
    SessionPlan p;
    p.minutes = 0;
    p.steps = 0;
    p.workSeconds = 0;
    p.restSeconds = -5;
    SessionState s = EvaluateSession(p, MsBase(), 10);
    CHECK(!s.finished);
    CHECK(s.step == 0);
    CHECK(EvaluateSession(p, MsBase(), 60).finished);  // One minute is the shortest.
}

TEST(session_plan_round_trips_through_ini) {
    std::wstring p = MakeTempDir() + L"config.ini";
    AppSettings a;
    SessionPlan& plan = a.strobe.session;
    plan.ramp = true;
    plan.minutes = 12;
    plan.steps = 6;
    plan.strobeFrom = 65.5;
    plan.strobeTo = 700;
    plan.visibleFrom = 120;
    plan.visibleTo = 80.25;
    plan.workSeconds = 90;
    plan.restSeconds = 30;
    SaveAppSettings(p, a);
    const SessionPlan b = LoadAppSettings(p).strobe.session;
    CHECK(b.ramp);
    CHECK(b.minutes == 12);
    CHECK(b.steps == 6);
    CHECK(b.strobeFrom == 65.5);
    CHECK(b.strobeTo == 700.0);
    CHECK(b.visibleFrom == 120.0);
    CHECK(b.visibleTo == 80.25);
    CHECK(b.workSeconds == 90);
    CHECK(b.restSeconds == 30);
}

TEST(session_plan_lives_in_profiles) {
    std::wstring p = MakeTempDir() + L"profile.ini";
    StrobeSettings a;
    a.session.ramp = true;
    a.session.steps = 5;
    SaveProfile(p, a);
    CHECK(LoadProfile(p, StrobeSettings{}).session.steps == 5);
}

TEST(old_config_without_session_gets_defaults) {
    std::wstring p = MakeTempDir() + L"config.ini";
    WriteTextFile(p, "[overlay]\r\non_frames=100\r\noff_frames=100\r\nrefresh_hz=400\r\n");
    AppSettings s = LoadAppSettings(p);
    const SessionPlan def;
    CHECK(!s.strobe.session.ramp);
    CHECK(s.strobe.session.minutes == def.minutes);
    CHECK(s.strobe.session.steps == def.steps);
    CHECK(s.strobe.session.restSeconds == 0);
    CHECK(!s.levelsSeeded);
}

TEST(garbage_session_values_fall_back) {
    std::wstring p = MakeTempDir() + L"config.ini";
    WriteTextFile(p, "[session]\r\nminutes=99999\r\nsteps=0\r\nwork_seconds=-3\r\nstrobe_to=-9\r\n");
    const SessionPlan s = LoadAppSettings(p).strobe.session;
    const SessionPlan def;
    CHECK(s.minutes == def.minutes);
    CHECK(s.steps == def.steps);
    CHECK(s.workSeconds == def.workSeconds);
    CHECK(s.strobeTo == def.strobeTo);
}

TEST(session_changes_never_need_a_recompose) {
    StrobeSettings a, b;
    b.session.ramp = true;
    b.session.minutes = 30;
    CHECK(!NeedsRecompose(a, b));
}

TEST(levels_seed_eight_profiles_once) {
    const std::wstring dir = MakeTempDir() + L"profiles\\";
    AppSettings s;
    CHECK(SeedLevelProfiles(dir, s));
    CHECK(s.levelsSeeded);
    const std::vector<std::wstring> names = ListProfiles(dir);
    CHECK(names.size() == 8);
    CHECK(names.front() == L"Level 1");
    CHECK(names.back() == L"Level 8");

    StrobeSettings one = LoadProfile(dir + L"Level 1.ini", StrobeSettings{});
    CHECK(one.timing.mode == TimingMode::Ms);
    CHECK(one.timing.onMs == 65.0);
    CHECK(one.timing.offMs == 100.0);
    CHECK(one.fill == FillKind::Color);
    CHECK(one.colorRgb == 0);
    CHECK(!one.maskEnabled);
    CHECK(LoadProfile(dir + L"Level 8.ini", StrobeSettings{}).timing.onMs == 700.0);
}

TEST(levels_never_overwrite_an_existing_file) {
    const std::wstring dir = MakeTempDir() + L"profiles\\";
    CreateDirectoryW((dir.substr(0, dir.size() - 1)).c_str(), nullptr);
    WriteTextFile(dir + L"Level 3.ini", "[overlay]\r\nunits=time\r\non_ms=999\r\n");
    AppSettings s;
    SeedLevelProfiles(dir, s);
    CHECK(LoadProfile(dir + L"Level 3.ini", StrobeSettings{}).timing.onMs == 999.0);
    CHECK(ListProfiles(dir).size() == 8);
}

TEST(levels_are_not_recreated_after_seeding) {
    const std::wstring dir = MakeTempDir() + L"profiles\\";
    AppSettings s;
    SeedLevelProfiles(dir, s);
    DeleteFileW((dir + L"Level 5.ini").c_str());

    // The marker survives a trip through config.ini.
    const std::wstring config = MakeTempDir() + L"config.ini";
    SaveAppSettings(config, s);
    AppSettings reloaded = LoadAppSettings(config);
    CHECK(reloaded.levelsSeeded);
    CHECK(!SeedLevelProfiles(dir, reloaded));
    CHECK(!Exists(dir + L"Level 5.ini"));
    CHECK(ListProfiles(dir).size() == 7);
}
