#include "core/score_history.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "core/csv.h"
#include "core/local_time.h"

namespace {

const char kHeader[] = "when,version,mean_abs_ms,mean_signed_ms,misses,trials,monitor_hz";

bool ParseNumber(const std::string& text, double& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    out = strtod(text.c_str(), &end);
    return end && *end == '\0' && std::isfinite(out);
}

}  // namespace

ScoreRow MakeScoreRow(const std::string& when, const TestScore& score, double monitorHz) {
    ScoreRow row;
    row.when = when;
    row.version = kTestVersion;
    row.meanAbsMs = score.meanAbsMs;
    row.meanSignedMs = score.meanSignedMs;
    row.misses = score.misses;
    row.trials = score.trials;
    row.monitorHz = monitorHz;
    return row;
}

std::string FormatScoreRow(const ScoreRow& row) {
    char buf[160];
    snprintf(buf, sizeof(buf), "%s,%d,%.3f,%.3f,%d,%d,%.2f", row.when.c_str(), row.version,
             row.meanAbsMs, row.meanSignedMs, row.misses, row.trials, row.monitorHz);
    return buf;
}

bool AppendScore(const std::wstring& path, const ScoreRow& row) {
    return AppendCsvLine(path, kHeader, FormatScoreRow(row));
}

std::vector<ScoreRow> ParseScoreLines(const std::vector<std::string>& lines) {
    std::vector<ScoreRow> rows;
    for (const std::string& line : lines) {
        const std::vector<std::string> f = SplitCsvLine(line);
        int64_t when;
        double version, abs, sgn, misses, trials, hz;
        if (f.size() != 7 || !ParseLocalSeconds(f[0], when) || !ParseNumber(f[1], version) ||
            !ParseNumber(f[2], abs) || !ParseNumber(f[3], sgn) || !ParseNumber(f[4], misses) ||
            !ParseNumber(f[5], trials) || !ParseNumber(f[6], hz)) {
            continue;  // Header, torn last line, or hand edits.
        }
        if (abs < 0 || trials < 1 || misses < 0 || misses > trials) continue;
        ScoreRow row;
        row.when = f[0];
        row.version = static_cast<int>(version);
        row.meanAbsMs = abs;
        row.meanSignedMs = sgn;
        row.misses = static_cast<int>(misses);
        row.trials = static_cast<int>(trials);
        row.monitorHz = hz;
        rows.push_back(row);
    }
    return rows;
}

std::vector<ScoreRow> LoadScores(const std::wstring& path) {
    std::string text;
    if (!ReadWholeFile(path, text, 8u << 20)) return {};
    return ParseScoreLines(SplitLines(text));
}

BestScore BestForVersion(const std::vector<ScoreRow>& rows, int version) {
    BestScore best;
    for (const ScoreRow& r : rows) {
        if (r.version != version) continue;
        // Strictly lower, so a tie keeps the date it was first reached.
        if (!best.has || r.meanAbsMs < best.meanAbsMs) {
            best.has = true;
            best.meanAbsMs = r.meanAbsMs;
            best.when = r.when;
        }
    }
    return best;
}

bool IsNewBest(const std::vector<ScoreRow>& before, const ScoreRow& row) {
    const BestScore best = BestForVersion(before, row.version);
    return best.has && row.meanAbsMs < best.meanAbsMs;
}

std::vector<float> ScoreSeries(const std::vector<ScoreRow>& rows, int version) {
    std::vector<float> series;
    for (const ScoreRow& r : rows) {
        if (r.version == version) series.push_back(static_cast<float>(r.meanAbsMs));
    }
    return series;
}

std::vector<float> RunningBest(const std::vector<float>& series) {
    std::vector<float> best;
    float low = 0.0f;
    for (size_t i = 0; i < series.size(); ++i) {
        low = i == 0 ? series[i] : std::min(low, series[i]);
        best.push_back(low);
    }
    return best;
}
