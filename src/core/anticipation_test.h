#pragma once
#include <cstdint>
#include <vector>

// Bump this when the trials or the scoring change. High scores only compare inside a version.
inline constexpr int kTestVersion = 1;
inline constexpr int kTestTrials = 10;
// A miss, or a click this far off, scores this much, so skipping hard trials can't help.
inline constexpr double kMissMs = 500.0;

struct TrialResult {
    double errorMs = 0.0;  // Click time minus arrival time. Misses carry kMissMs.
    bool miss = false;
};

struct TestScore {
    double meanAbsMs = 0.0;     // Lower is better.
    double meanSignedMs = 0.0;  // Positive is late. Averaged over trials that weren't misses.
    int misses = 0;
    int trials = 0;
};

TestScore ScoreResults(const std::vector<TrialResult>& results);

enum class TestPhase { Waiting, Moving, Done };

struct AnticipationView {
    TestPhase phase = TestPhase::Waiting;
    bool dotVisible = false;
    double position = 0.0;  // 0 at the start, 1 on the line.
    int trial = 0;          // 1-based.
    bool hasLast = false;
    TrialResult last;
};

// One test: kTestTrials dots that move toward a line and vanish part way. The caller supplies
// every time, in seconds on one clock, and every click, so there is no clock in here.
class AnticipationTest {
public:
    explicit AnticipationTest(uint32_t seed);

    void Start(double now);
    void Update(double now);
    void Click(double now);

    bool Finished() const { return phase_ == TestPhase::Done; }
    AnticipationView View(double now) const;
    // When the current dot starts, vanishes and reaches the line. Not valid once Finished.
    struct Timing {
        double start, hide, arrival;
    };
    Timing CurrentTrial() const { return {trialStart_, HideTime(), Arrival()}; }
    const std::vector<TrialResult>& Results() const { return results_; }
    TestScore Score() const { return ScoreResults(results_); }

private:
    struct Plan {
        double gapSec;     // Quiet time before the dot starts.
        double travelSec;  // Start to line.
        double hideFrac;   // Share of the way at which the dot vanishes.
    };

    void Advance(double now);
    void EndTrial(double endTime, TrialResult result);
    double Arrival() const { return trialStart_ + plans_[index_].travelSec; }
    double HideTime() const { return trialStart_ + plans_[index_].travelSec * plans_[index_].hideFrac; }

    std::vector<Plan> plans_;
    std::vector<TrialResult> results_;
    TestPhase phase_ = TestPhase::Waiting;
    bool started_ = false;
    int index_ = 0;
    double trialStart_ = 0.0;  // When the current dot starts moving.
};
