#include "test.h"

#include "progress.h"
#include "reference_picture.h"
#include "test_settings.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>

namespace test {

namespace {

// The outcome checks write into: the running test's, or a nested one while a framework test runs a body.
Outcome* currentOutcome = nullptr;

void print(const std::string& text) {
    std::fputs(text.c_str(), stdout);
}

// A test runs when no names were asked for, or when its name contains one of them.
bool isWanted(const Test& test, const std::vector<std::string_view>& wanted) {
    if (wanted.empty()) {
        return true;
    }
    return std::ranges::any_of(wanted, [&](std::string_view part) { return test.name.contains(part); });
}

} // namespace

std::vector<Test>& allTests() {
    static std::vector<Test> tests;
    return tests;
}

Registrar::Registrar(std::string_view name, TestFunction function, std::string_view file, int line) {
    allTests().push_back({.name = name, .function = function, .file = file, .line = line});
}

void recordFailure(std::string_view file, int line, std::string_view message) {
    if (currentOutcome == nullptr) {
        throw std::logic_error("a check ran outside a test");
    }
    currentOutcome->failures.push_back(std::format("{}:{}: {}", file, line, message));
}

std::string readSourceFile(std::string_view pathFromRoot) {
    const std::string path = std::format("{}/{}", OCELOT_SOURCE_DIR, pathFromRoot);
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error(std::format("cannot read {}", path));
    }
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

Outcome runTest(const Test& test) {
    Outcome outcome;
    Outcome* outer = std::exchange(currentOutcome, &outcome);
    try {
        test.function();
    } catch (const RequireFailed&) {
        // Already recorded by the REQUIRE that threw; it only stops this test.
    } catch (const std::exception& error) {
        outcome.failures.push_back(std::format("{}:{}: threw: {}", test.file, test.line, error.what()));
    } catch (...) {
        outcome.failures.push_back(
            std::format("{}:{}: threw something that is not a std::exception", test.file, test.line));
    }
    currentOutcome = outer;
    return outcome;
}

} // namespace test

namespace {

// The tests asked for, in the same order every run: files register in no fixed order, so sorted by file and line.
std::vector<test::Test> selectTests(const std::vector<std::string_view>& wanted) {
    std::vector<test::Test> tests;
    for (const test::Test& test : test::allTests()) {
        if (test::isWanted(test, wanted)) {
            tests.push_back(test);
        }
    }
    std::ranges::sort(tests, {}, [](const test::Test& test) { return std::pair(test.file, test.line); });
    return tests;
}

std::string readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// This run's times replace last run's; tests not run this time keep theirs, so a filtered run loses nothing.
void saveTimes(const std::string& path, test::TestTimes times, const std::vector<test::TestTime>& thisRun) {
    for (const test::TestTime& time : thisRun) {
        times.insert_or_assign(std::string(time.name), time.seconds);
    }
    std::vector<test::TestTime> all;
    for (const auto& [name, seconds] : times) {
        all.push_back({.name = name, .seconds = seconds});
    }
    std::ofstream(path, std::ios::binary) << test::formatTestTimes(all);
}

// Prints a failed test's messages; returns whether it passed.
bool report(const test::Test& test, const test::Outcome& outcome) {
    if (outcome.failures.empty()) {
        return true;
    }
    test::print(std::format("FAILED {}\n", test.name));
    for (const std::string& failure : outcome.failures) {
        test::print(std::format("  {}\n", failure));
    }
    return false;
}

// Each "--set key=value" taken out of the arguments, in order.
std::vector<core::SettingEntry> takeSetOptions(std::vector<std::string_view>& arguments) {
    std::vector<core::SettingEntry> entries;
    for (auto at = arguments.begin(); at != arguments.end();) {
        if (*at != "--set") {
            ++at;
            continue;
        }
        if (at + 1 == arguments.end()) {
            throw std::invalid_argument("--set needs key=value");
        }
        entries.push_back(core::parseSetOption(*(at + 1)));
        at = arguments.erase(at, at + 2);
    }
    return entries;
}

// The test runner's own clock: timing tests is not the engine, so rule 10's clock interface does not apply here.
double secondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

// tests.exe [--times] [--save-references] [--set key=value]... [name...]: runs every test, or those whose names
// contain one of the given parts, with the progress bar on the window. --times lists the slowest tests after;
// --save-references saves the pictures reference checks see as their references (ninja reftest-save); --set gives
// tests drawing for the eye other settings. Exit code 1 on failure, or on a --set without key=value.
int main(int argumentCount, char** arguments) {
    std::vector<std::string_view> wanted(arguments + 1, arguments + argumentCount);
    bool showTimes = std::erase(wanted, "--times") > 0;
    test::setSavingReferences(std::erase(wanted, "--save-references") > 0);
    try {
        test::setTestSettings(takeSetOptions(wanted));
    } catch (const std::invalid_argument& error) {
        test::print(std::format("{}\n", error.what()));
        return 1;
    }

    std::vector<test::Test> tests = selectTests(wanted);
    // A filter that matches nothing is a typo, not a pass.
    if (tests.empty()) {
        test::print("No test matches.\n");
        return 1;
    }

    std::vector<std::string_view> names;
    for (const test::Test& test : tests) {
        names.push_back(test.name);
    }
    std::string timesPath = test::timesFilePath(arguments[0]);
    test::TestTimes lastTimes = test::parseTestTimes(readFile(timesPath));
    std::vector<double> expected = test::expectedTestSeconds(names, lastTimes);

    test::ProgressState state = {.total = tests.size(), .current = ""};
    for (double seconds : expected) {
        state.expectedTotal += seconds;
    }
    test::ConsoleProgress progress;
    std::vector<test::TestTime> thisRun;
    int failed = 0;
    auto runStart = std::chrono::steady_clock::now();

    for (std::size_t index = 0; index < tests.size(); ++index) {
        state.current = tests[index].name;
        state.elapsed = secondsSince(runStart);
        progress.show(state);

        auto testStart = std::chrono::steady_clock::now();
        test::Outcome outcome = test::runTest(tests[index]);
        thisRun.push_back({.name = tests[index].name, .seconds = secondsSince(testStart)});
        state.done++;
        state.expectedDone += expected[index];
        if (!report(tests[index], outcome)) {
            failed++;
        }
    }

    state.elapsed = secondsSince(runStart);
    progress.finish(state);
    saveTimes(timesPath, lastTimes, thisRun);

    test::print(std::format("{} tests, {} failed\n", tests.size(), failed));
    if (showTimes) {
        test::print(test::slowestTests(thisRun, 30));
    }
    return failed == 0 ? 0 : 1;
}
