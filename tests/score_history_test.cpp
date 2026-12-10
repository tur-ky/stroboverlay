#include "core/csv.h"
#include "core/local_time.h"
#include "core/score_history.h"
#include "temp.h"
#include "test.h"

namespace {

ScoreRow Row(const char* when, int version, double abs) {
    ScoreRow r;
    r.when = when;
    r.version = version;
    r.meanAbsMs = abs;
    r.meanSignedMs = -3.5;
    r.misses = 1;
    r.trials = 10;
    r.monitorHz = 399.0;
    return r;
}

}  // namespace

TEST(local_time_formats_and_parses) {
    const int64_t t = LocalSecondsFromParts(2026, 11, 5, 8, 9, 4);
    CHECK(FormatLocalSeconds(t) == "2026-11-05 08:09:04");
    int64_t back = 0;
    CHECK(ParseLocalSeconds("2026-11-05 08:09:04", back));
    CHECK(back == t);
    CHECK(LocalSecondsFromParts(2026, 11, 6, 0, 0, 0) - LocalSecondsFromParts(2026, 11, 5, 0, 0, 0) ==
          86400);
    // 2028 is a leap year, 2027 is not.
    CHECK(LocalSecondsFromParts(2028, 3, 1, 0, 0, 0) - LocalSecondsFromParts(2028, 2, 28, 0, 0, 0) ==
          2 * 86400);
    CHECK(LocalSecondsFromParts(2027, 3, 1, 0, 0, 0) - LocalSecondsFromParts(2027, 2, 28, 0, 0, 0) ==
          86400);
    CHECK(FormatLocalSeconds(LocalSecondsFromParts(2028, 2, 29, 23, 59, 59)) == "2028-02-29 23:59:59");
}

TEST(local_time_rejects_bad_text) {
    int64_t out = 0;
    CHECK(!ParseLocalSeconds("", out));
    CHECK(!ParseLocalSeconds("2026-13-05 08:09:04", out));
    CHECK(!ParseLocalSeconds("2026-11-05 25:09:04", out));
    CHECK(!ParseLocalSeconds("2026-11-05 08:09:04 extra", out));
    CHECK(!ParseLocalSeconds("when", out));
}

TEST(csv_quotes_only_when_needed_and_round_trips) {
    CHECK(CsvField("plain") == "plain");
    const std::string tricky = "a, \"b\" c";
    CHECK(CsvField(tricky) == "\"a, \"\"b\"\" c\"");
    const auto f = SplitCsvLine(CsvField(tricky) + ",x,");
    CHECK(f.size() == 3);
    CHECK(f[0] == tricky);
    CHECK(f[1] == "x");
    CHECK(f[2].empty());
}

TEST(csv_splits_lines_of_either_ending) {
    const auto lines = SplitLines("a\r\nb\nc");
    CHECK(lines.size() == 3);
    CHECK(lines[0] == "a");
    CHECK(lines[2] == "c");
}

TEST(csv_utf8_round_trips) {
    const std::wstring name = L"aim éè warm";
    CHECK(WideFromUtf8(Utf8FromWide(name)) == name);
}

TEST(scores_round_trip_through_the_file_and_make_the_folder) {
    const std::wstring path = MakeTempDir() + L"stats\\test_scores.csv";
    CHECK(AppendScore(path, Row("2026-11-05 08:00:00", kTestVersion, 31.25)));
    CHECK(AppendScore(path, Row("2026-11-06 09:30:10", kTestVersion, 27.5)));
    const auto rows = LoadScores(path);
    CHECK(rows.size() == 2);
    CHECK(rows[1].when == "2026-11-06 09:30:10");
    CHECK(rows[1].version == kTestVersion);
    CHECK_NEAR(rows[0].meanAbsMs, 31.25, 1e-3);
    CHECK_NEAR(rows[0].meanSignedMs, -3.5, 1e-3);
    CHECK(rows[0].misses == 1);
    CHECK(rows[0].trials == 10);
    CHECK_NEAR(rows[0].monitorHz, 399.0, 1e-2);
}

TEST(a_missing_score_file_loads_as_empty) {
    CHECK(LoadScores(MakeTempDir() + L"nothing.csv").empty());
}

TEST(malformed_score_rows_are_skipped) {
    const std::vector<std::string> lines = {
        "when,version,mean_abs_ms,mean_signed_ms,misses,trials,monitor_hz",  // Header.
        FormatScoreRow(Row("2026-11-05 08:00:00", 1, 20.0)),
        "garbage",
        "2026-11-05 08:00:00,1,abc,0,0,10,399",
        "not a date,1,20,0,0,10,399",
        "2026-11-05 08:00:00,1,20,0,0,10",           // Too few fields.
        "2026-11-05 08:00:00,1,20,0,11,10,399",      // More misses than trials.
        "2026-11-05 08:00:00,1,-5,0,0,10,399",       // Negative error.
        "",
        FormatScoreRow(Row("2026-11-07 08:00:00", 1, 18.0)),
        "2026-11-08 08:00:00,1,19.5,0,0",            // Torn last line.
    };
    const auto rows = ParseScoreLines(lines);
    CHECK(rows.size() == 2);
    CHECK(rows[0].when == "2026-11-05 08:00:00");
    CHECK(rows[1].when == "2026-11-07 08:00:00");
}

TEST(best_score_only_counts_the_same_version) {
    const std::vector<ScoreRow> rows = {Row("2026-11-01 10:00:00", 1, 30.0),
                                        Row("2026-11-02 10:00:00", 2, 10.0),
                                        Row("2026-11-03 10:00:00", 1, 25.0),
                                        Row("2026-11-04 10:00:00", 1, 25.0),
                                        Row("2026-11-05 10:00:00", 1, 40.0)};
    const BestScore v1 = BestForVersion(rows, 1);
    CHECK(v1.has);
    CHECK_NEAR(v1.meanAbsMs, 25.0, 1e-9);
    CHECK(v1.when == "2026-11-03 10:00:00");  // A tie keeps the first date.
    CHECK_NEAR(BestForVersion(rows, 2).meanAbsMs, 10.0, 1e-9);
    CHECK(!BestForVersion(rows, 3).has);
    CHECK(!BestForVersion({}, 1).has);
}

TEST(new_best_needs_an_earlier_score_to_beat) {
    const std::vector<ScoreRow> rows = {Row("2026-11-01 10:00:00", 1, 30.0),
                                        Row("2026-11-02 10:00:00", 2, 5.0)};
    CHECK(IsNewBest(rows, Row("2026-11-03 10:00:00", 1, 29.0)));
    CHECK(!IsNewBest(rows, Row("2026-11-03 10:00:00", 1, 30.0)));
    CHECK(!IsNewBest(rows, Row("2026-11-03 10:00:00", 1, 31.0)));
    // Version 2 has a 5 ms record; a version 3 test has nothing to beat.
    CHECK(!IsNewBest(rows, Row("2026-11-03 10:00:00", 3, 1.0)));
    CHECK(!IsNewBest({}, Row("2026-11-03 10:00:00", 1, 1.0)));
}

TEST(series_and_running_best_follow_the_version) {
    const std::vector<ScoreRow> rows = {Row("2026-11-01 10:00:00", 1, 30.0),
                                        Row("2026-11-02 10:00:00", 2, 10.0),
                                        Row("2026-11-03 10:00:00", 1, 35.0),
                                        Row("2026-11-04 10:00:00", 1, 22.0)};
    const auto series = ScoreSeries(rows, 1);
    CHECK(series.size() == 3);
    const auto best = RunningBest(series);
    CHECK(best.size() == 3);
    CHECK_NEAR(best[0], 30.0, 1e-6);
    CHECK_NEAR(best[1], 30.0, 1e-6);
    CHECK_NEAR(best[2], 22.0, 1e-6);
    CHECK(RunningBest({}).empty());
}

TEST(make_score_row_records_version_and_monitor) {
    TestScore s;
    s.meanAbsMs = 12.0;
    s.meanSignedMs = 2.0;
    s.misses = 2;
    s.trials = 10;
    const ScoreRow r = MakeScoreRow("2026-11-05 08:00:00", s, 399.0);
    CHECK(r.version == kTestVersion);
    CHECK_NEAR(r.monitorHz, 399.0, 1e-9);
    CHECK(r.misses == 2);
}
