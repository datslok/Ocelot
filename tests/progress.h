#pragma once

#include <cstddef>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// The test run's progress bar: a line as each test starts, scrolling down, filled by the share of the expected time
// done (each test expected to take as long as last run, kept in a times file beside tests.exe), with the time left
// and the test running.
namespace test {

// Last run's seconds per test name. std::less<> lets a string_view look up a std::string key without a copy.
using TestTimes = std::map<std::string, double, std::less<>>;

struct TestTime {
    std::string_view name;
    double seconds;
};

// The times file: a line per test, its seconds then its name. Lines that are not that are skipped.
TestTimes parseTestTimes(std::string_view text);
std::string formatTestTimes(const std::vector<TestTime>& times);

// How long each test is expected to take: last run's time, else the mean of the known ones (1 s with none known).
std::vector<double> expectedTestSeconds(const std::vector<std::string_view>& names, const TestTimes& last);

struct ProgressState {
    std::size_t done = 0;
    std::size_t total = 0;
    double expectedDone = 0.0;  // the expected seconds of the tests done
    double expectedTotal = 0.0; // and of all of them
    double elapsed = 0.0;       // the seconds this run has taken so far
    std::string_view current;   // the test running
};

// The bar barWidth characters wide, the share done, the count, the time left at this run's pace, the test.
std::string progressLine(const ProgressState& state, int barWidth);

// The run's last line: the bar full and the whole run's time.
std::string finishedLine(const ProgressState& state, int barWidth);

// The times file beside the program, from the program's path as the command line gave it.
std::string timesFilePath(std::string_view program);

// For --times: the count slowest tests, slowest first, each with its seconds and share of the whole run.
std::string slowestTests(std::vector<TestTime> times, std::size_t count);

// The bar on the window. It writes to the window itself, not to stdout, so the bar shows while the results go to a
// log. With no window (CI, or not on Windows) it shows nothing.
class ConsoleProgress {
public:
    ConsoleProgress();
    ~ConsoleProgress();
    ConsoleProgress(const ConsoleProgress&) = delete;
    ConsoleProgress& operator=(const ConsoleProgress&) = delete;

    // A line per test, scrolling: the last line is the test running.
    void show(const ProgressState& state);
    void finish(const ProgressState& state);

private:
    void write(const std::string& line);

    std::FILE* console = nullptr;
};

} // namespace test
