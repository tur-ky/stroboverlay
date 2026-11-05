#pragma once
#include <vector>

#include "core/anticipation_test.h"
#include "core/score_history.h"

// What the Progress section shows. The app fills it in each frame; the menu only reads it.
struct ProgressState {
    bool testRunning = false;
    AnticipationView testView;
    std::vector<ScoreRow> scores;
    bool newBest = false;  // The test that just finished set a record.
};

struct ProgressActions {
    bool startTest = false;
    bool cancelTest = false;
};
