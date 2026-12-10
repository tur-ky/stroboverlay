#include "core/anticipation_test.h"

#include <algorithm>
#include <cmath>

namespace {

// Fixed ranges, so scores stay comparable from one test to the next.
const double kGapMin = 0.8, kGapMax = 1.4;
const double kTravelMin = 0.8, kTravelMax = 1.6;
const double kHideMin = 0.35, kHideMax = 0.65;

// xorshift32: tiny, and gives the same numbers on every compiler.
struct Rng {
    uint32_t state;
    double Range(double lo, double hi) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return lo + (hi - lo) * (state / 4294967296.0);
    }
};

}  // namespace

TestScore ScoreResults(const std::vector<TrialResult>& results) {
    TestScore score;
    score.trials = static_cast<int>(results.size());
    double absSum = 0.0, signedSum = 0.0;
    int hits = 0;
    for (const TrialResult& r : results) {
        absSum += std::fabs(r.errorMs);
        if (r.miss) {
            ++score.misses;
        } else {
            signedSum += r.errorMs;
            ++hits;
        }
    }
    if (score.trials > 0) score.meanAbsMs = absSum / score.trials;
    if (hits > 0) score.meanSignedMs = signedSum / hits;
    return score;
}

AnticipationTest::AnticipationTest(uint32_t seed) {
    Rng rng{seed ? seed : 0x9E3779B9u};
    for (int i = 0; i < 4; ++i) rng.Range(0, 1);  // Small seeds start out correlated.
    for (int i = 0; i < kTestTrials; ++i) {
        Plan p;
        p.gapSec = rng.Range(kGapMin, kGapMax);
        p.travelSec = rng.Range(kTravelMin, kTravelMax);
        p.hideFrac = rng.Range(kHideMin, kHideMax);
        plans_.push_back(p);
    }
}

void AnticipationTest::Start(double now) {
    started_ = true;
    phase_ = TestPhase::Waiting;
    index_ = 0;
    results_.clear();
    trialStart_ = now + plans_[0].gapSec;
}

void AnticipationTest::EndTrial(double endTime, TrialResult result) {
    results_.push_back(result);
    if (++index_ >= kTestTrials) {
        phase_ = TestPhase::Done;
        return;
    }
    phase_ = TestPhase::Waiting;
    trialStart_ = endTime + plans_[index_].gapSec;
}

void AnticipationTest::Advance(double now) {
    while (started_ && phase_ != TestPhase::Done) {
        if (phase_ == TestPhase::Waiting) {
            if (now < trialStart_) return;
            phase_ = TestPhase::Moving;
        }
        // No click in time. The next gap counts from the deadline, not from when we noticed.
        const double deadline = Arrival() + kMissMs / 1000.0;
        if (now < deadline) return;
        EndTrial(deadline, {kMissMs, true});
    }
}

void AnticipationTest::Update(double now) {
    Advance(now);
}

void AnticipationTest::Click(double now) {
    Advance(now);
    if (phase_ != TestPhase::Moving) return;  // Clicks between dots don't count.
    if (now < HideTime()) {
        EndTrial(now, {kMissMs, true});
        return;
    }
    const double errorMs = std::clamp((now - Arrival()) * 1000.0, -kMissMs, kMissMs);
    EndTrial(now, {errorMs, false});
}

AnticipationView AnticipationTest::View(double now) const {
    AnticipationView v;
    v.phase = phase_;
    v.trial = std::min(index_ + 1, kTestTrials);
    if (!results_.empty()) {
        v.hasLast = true;
        v.last = results_.back();
    }
    if (phase_ == TestPhase::Moving) {
        const Plan& p = plans_[index_];
        const double progress = std::clamp((now - trialStart_) / p.travelSec, 0.0, 1.0);
        v.position = progress;
        v.dotVisible = progress < p.hideFrac;
    }
    return v;
}
