#pragma once
#include <string>
#include <vector>

#include "core/anticipation_test.h"

struct ScoreRow {
    std::string when;  // Local "YYYY-MM-DD HH:MM:SS".
    int version = 0;
    double meanAbsMs = 0.0;
    double meanSignedMs = 0.0;
    int misses = 0;
    int trials = 0;
    double monitorHz = 0.0;
};

ScoreRow MakeScoreRow(const std::string& when, const TestScore& score, double monitorHz);

// Append-only. Rows that don't parse are skipped on load.
bool AppendScore(const std::wstring& path, const ScoreRow& row);
std::vector<ScoreRow> LoadScores(const std::wstring& path);
std::vector<ScoreRow> ParseScoreLines(const std::vector<std::string>& lines);
std::string FormatScoreRow(const ScoreRow& row);

// Scores from other test versions aren't comparable, so everything below filters by version.
struct BestScore {
    bool has = false;
    double meanAbsMs = 0.0;
    std::string when;
};
BestScore BestForVersion(const std::vector<ScoreRow>& rows, int version);
// True when row beats every earlier score of its version. The first score never counts.
bool IsNewBest(const std::vector<ScoreRow>& before, const ScoreRow& row);
std::vector<float> ScoreSeries(const std::vector<ScoreRow>& rows, int version);
// Best so far after each score in the series.
std::vector<float> RunningBest(const std::vector<float>& series);
