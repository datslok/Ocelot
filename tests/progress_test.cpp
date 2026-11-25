#include "test.h"

#include "progress.h"

#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace {

double timeOf(const test::TestTimes& times, std::string_view name) {
    auto found = times.find(name);
    return found == times.end() ? -1.0 : found->second;
}

} // namespace

TEST(timesAreReadOnePerLine) {
    test::TestTimes times = test::parseTestTimes("0.5 first\n1.25 second\n");
    CHECK_EQUAL(times.size(), 2);
    CHECK_EQUAL(timeOf(times, "first"), 0.5);
    CHECK_EQUAL(timeOf(times, "second"), 1.25);
}

// The file is ours, but it may be cut short or edited by hand: a bad line is skipped, never trusted.
TEST(badTimeLinesAreSkipped) {
    test::TestTimes times = test::parseTestTimes("garbage\n-1 negative\n2\nnan notANumber\ninf endless\n\n0.25 good");
    CHECK_EQUAL(times.size(), 1);
    CHECK_EQUAL(timeOf(times, "good"), 0.25);
}

TEST(writtenTimesReadBack) {
    std::string text = test::formatTestTimes({{.name = "fast", .seconds = 0.001}, {.name = "slow", .seconds = 2.5}});
    CHECK_EQUAL(text, std::string("0.001 fast\n2.500 slow\n"));
    test::TestTimes times = test::parseTestTimes(text);
    CHECK_EQUAL(timeOf(times, "fast"), 0.001);
    CHECK_EQUAL(timeOf(times, "slow"), 2.5);
}

TEST(aNewTestIsExpectedToTakeTheMeanOfTheKnownOnes) {
    test::TestTimes last = {{"a", 1.0}, {"b", 3.0}};
    std::vector<double> expected = test::expectedTestSeconds({"a", "new", "b"}, last);
    REQUIRE_EQUAL(expected.size(), 3);
    CHECK_EQUAL(expected[0], 1.0);
    CHECK_EQUAL(expected[1], 2.0);
    CHECK_EQUAL(expected[2], 3.0);
}

TEST(withNoTimesKnownEachTestIsExpectedToTakeOneSecond) {
    std::vector<double> expected = test::expectedTestSeconds({"a", "b"}, {});
    REQUIRE_EQUAL(expected.size(), 2);
    CHECK_EQUAL(expected[0], 1.0);
    CHECK_EQUAL(expected[1], 1.0);
}

// A quarter of the expected time done in 2 s: this run goes at twice last run's pace, so the 3 s left take 6.
TEST(theBarShowsTheShareDoneAndTheTimeLeftAtThisRunsPace) {
    test::ProgressState state = {
        .done = 1, .total = 4, .expectedDone = 1.0, .expectedTotal = 4.0, .elapsed = 2.0, .current = "third"};
    CHECK_EQUAL(test::progressLine(state, 8), std::string("[##------]  25%  1/4  ~6 s left  third"));
}

TEST(atTheStartTheTimeLeftIsAllOfIt) {
    test::ProgressState state = {.total = 2, .expectedTotal = 3.0, .current = "first"};
    CHECK_EQUAL(test::progressLine(state, 4), std::string("[----]   0%  0/2  ~3 s left  first"));
}

TEST(theBarNeverOverflows) {
    test::ProgressState beyond = {
        .done = 2, .total = 2, .expectedDone = 5.0, .expectedTotal = 4.0, .elapsed = 1.0, .current = ""};
    CHECK_EQUAL(test::progressLine(beyond, 4), std::string("[####] 100%  2/2  ~0 s left  "));
    test::ProgressState empty = {};
    CHECK_EQUAL(test::progressLine(empty, 4), std::string("[----]   0%  0/0  ~0 s left  "));
}

TEST(theLastLineSaysHowLongTheRunTook) {
    test::ProgressState state = {
        .done = 4, .total = 4, .expectedDone = 4.0, .expectedTotal = 4.0, .elapsed = 2.4, .current = ""};
    CHECK_EQUAL(test::finishedLine(state, 8), std::string("[########] 100%  4/4  done in 2 s"));
}

TEST(theTimesFileSitsBesideTheProgram) {
    CHECK_EQUAL(test::timesFilePath("build/release/tests.exe"), std::string("build/release/test_times.txt"));
    CHECK_EQUAL(test::timesFilePath(R"(E:\Code\tests.exe)"), std::string(R"(E:\Code\test_times.txt)"));
    CHECK_EQUAL(test::timesFilePath("tests.exe"), std::string("test_times.txt"));
}

// Slowest first, ties in the order given, each with its share of the whole run.
TEST(theSlowestTestsAreListedFirst) {
    std::vector<test::TestTime> times = {
        {.name = "a", .seconds = 1.0}, {.name = "b", .seconds = 3.0}, {.name = "c", .seconds = 0.0}};
    CHECK_EQUAL(test::slowestTests(times, 2), std::string("   3.000 s   75.0%  b\n   1.000 s   25.0%  a\n"));
    std::string all = test::slowestTests(times, 9);
    CHECK_EQUAL(std::ranges::count(all, '\n'), 3);
}

TEST(aRunThatTookNoTimeListsNoShares) {
    std::vector<test::TestTime> times = {{.name = "a", .seconds = 0.0}};
    CHECK_EQUAL(test::slowestTests(times, 1), std::string("   0.000 s    0.0%  a\n"));
}
