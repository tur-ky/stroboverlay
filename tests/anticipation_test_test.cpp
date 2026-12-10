#include <vector>

#include "core/anticipation_test.h"
#include "test.h"

namespace {

const uint32_t kSeed = 12345;

// Clicks every dot offsetMs after it reaches the line. Returns the time of the last click.
double PlayAll(AnticipationTest& t, double offsetMs) {
    t.Start(0.0);
    double last = 0.0;
    while (!t.Finished()) {
        last = t.CurrentTrial().arrival + offsetMs / 1000.0;
        t.Click(last);
    }
    return last;
}

}  // namespace

TEST(anticipation_same_seed_gives_same_trials) {
    AnticipationTest a(kSeed), b(kSeed), c(kSeed + 1);
    a.Start(0.0);
    b.Start(0.0);
    c.Start(0.0);
    CHECK(a.CurrentTrial().arrival == b.CurrentTrial().arrival);
    CHECK(a.CurrentTrial().hide == b.CurrentTrial().hide);
    CHECK(a.CurrentTrial().arrival != c.CurrentTrial().arrival);
}

TEST(anticipation_trials_stay_inside_the_fixed_ranges) {
    for (uint32_t seed = 1; seed < 200; ++seed) {
        AnticipationTest t(seed);
        t.Start(0.0);
        for (int i = 0; i < kTestTrials; ++i) {
            const auto tr = t.CurrentTrial();
            const double travel = tr.arrival - tr.start;
            const double frac = (tr.hide - tr.start) / travel;
            CHECK(travel >= 0.8 && travel <= 1.6);
            CHECK(frac >= 0.35 && frac <= 0.65);
            t.Click(tr.arrival);
        }
        CHECK(t.Finished());
    }
}

TEST(anticipation_dot_shows_then_vanishes_then_reaches_the_line) {
    AnticipationTest t(kSeed);
    t.Start(0.0);
    const auto tr = t.CurrentTrial();

    t.Update(tr.start - 0.01);
    CHECK(t.View(tr.start - 0.01).phase == TestPhase::Waiting);
    CHECK(!t.View(tr.start - 0.01).dotVisible);

    const double before = tr.start + (tr.hide - tr.start) * 0.5;
    t.Update(before);
    AnticipationView v = t.View(before);
    CHECK(v.phase == TestPhase::Moving);
    CHECK(v.dotVisible);
    CHECK(v.position > 0.1 && v.position < 0.4);

    const double after = tr.hide + 0.001;
    t.Update(after);
    CHECK(!t.View(after).dotVisible);

    t.Update(tr.arrival);
    CHECK_NEAR(t.View(tr.arrival).position, 1.0, 1e-9);
    CHECK(!t.View(tr.arrival).dotVisible);
}

TEST(anticipation_perfect_clicks_score_zero) {
    AnticipationTest t(kSeed);
    PlayAll(t, 0.0);
    CHECK(t.Finished());
    const TestScore s = t.Score();
    CHECK(s.trials == kTestTrials);
    CHECK(s.misses == 0);
    CHECK_NEAR(s.meanAbsMs, 0.0, 1e-6);
    CHECK_NEAR(s.meanSignedMs, 0.0, 1e-6);
}

TEST(anticipation_steady_lateness_is_the_score) {
    AnticipationTest late(kSeed);
    PlayAll(late, 20.0);
    CHECK_NEAR(late.Score().meanAbsMs, 20.0, 1e-6);
    CHECK_NEAR(late.Score().meanSignedMs, 20.0, 1e-6);

    AnticipationTest early(kSeed);
    PlayAll(early, -35.0);
    CHECK_NEAR(early.Score().meanAbsMs, 35.0, 1e-6);
    CHECK_NEAR(early.Score().meanSignedMs, -35.0, 1e-6);
    CHECK(early.Score().misses == 0);
}

TEST(anticipation_click_before_the_dot_vanishes_is_a_miss) {
    AnticipationTest t(kSeed);
    t.Start(0.0);
    const auto first = t.CurrentTrial();
    t.Click(first.hide - 0.05);
    CHECK(t.Results().size() == 1);
    CHECK(t.Results()[0].miss);
    CHECK_NEAR(t.Results()[0].errorMs, kMissMs, 1e-9);

    // The next dot waits out its gap from the click, so it can't already be moving.
    const auto second = t.CurrentTrial();
    CHECK(second.start > first.hide - 0.05);
    CHECK(t.View(second.start - 0.001).phase != TestPhase::Moving);
}

TEST(anticipation_no_click_in_time_is_a_miss_and_the_test_moves_on) {
    AnticipationTest t(kSeed);
    t.Start(0.0);
    const auto first = t.CurrentTrial();
    t.Update(first.arrival + 0.499);
    CHECK(t.Results().empty());
    t.Update(first.arrival + 0.501);
    CHECK(t.Results().size() == 1);
    CHECK(t.Results()[0].miss);
    CHECK_NEAR(t.Results()[0].errorMs, kMissMs, 1e-9);
}

TEST(anticipation_a_test_nobody_clicks_scores_all_misses) {
    AnticipationTest t(kSeed);
    t.Start(0.0);
    t.Update(1000.0);  // One long stall still plays out every trial.
    CHECK(t.Finished());
    const TestScore s = t.Score();
    CHECK(s.misses == kTestTrials);
    CHECK_NEAR(s.meanAbsMs, kMissMs, 1e-9);
    CHECK_NEAR(s.meanSignedMs, 0.0, 1e-9);
}

TEST(anticipation_skipping_trials_never_beats_playing_them) {
    AnticipationTest played(kSeed), skipped(kSeed);
    PlayAll(played, 40.0);
    skipped.Start(0.0);
    skipped.Update(1000.0);
    CHECK(skipped.Score().meanAbsMs > played.Score().meanAbsMs);
}

TEST(anticipation_clicks_between_dots_are_ignored) {
    AnticipationTest t(kSeed);
    t.Start(0.0);
    const auto first = t.CurrentTrial();
    t.Click(first.start * 0.5);
    CHECK(t.Results().empty());
    CHECK(!t.Finished());
}

TEST(anticipation_very_late_clicks_cap_at_a_miss) {
    AnticipationTest t(kSeed);
    t.Start(0.0);
    const auto tr = t.CurrentTrial();
    t.Click(tr.arrival + 0.4999);
    CHECK(!t.Results()[0].miss);
    CHECK(t.Results()[0].errorMs <= kMissMs);
}

TEST(anticipation_signed_mean_leaves_misses_out) {
    std::vector<TrialResult> r = {{10.0, false}, {30.0, false}, {kMissMs, true}};
    const TestScore s = ScoreResults(r);
    CHECK(s.trials == 3);
    CHECK(s.misses == 1);
    CHECK_NEAR(s.meanAbsMs, (10.0 + 30.0 + kMissMs) / 3.0, 1e-9);
    CHECK_NEAR(s.meanSignedMs, 20.0, 1e-9);
}

TEST(anticipation_late_and_early_errors_cancel_in_the_signed_mean_only) {
    std::vector<TrialResult> r = {{-20.0, false}, {20.0, false}};
    const TestScore s = ScoreResults(r);
    CHECK_NEAR(s.meanAbsMs, 20.0, 1e-9);
    CHECK_NEAR(s.meanSignedMs, 0.0, 1e-9);
}

TEST(anticipation_ignores_input_before_start_and_after_finish) {
    AnticipationTest t(kSeed);
    t.Click(1.0);
    t.Update(100.0);
    CHECK(t.Results().empty());
    PlayAll(t, 0.0);
    const size_t n = t.Results().size();
    t.Click(1000.0);
    t.Update(2000.0);
    CHECK(t.Results().size() == n);
}
