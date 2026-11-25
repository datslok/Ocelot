#include "test.h"

#include <algorithm>
#include <cstdio>
#include <exception>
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

// tests.exe [name...]: runs every test, or those whose names contain one of the given parts. Exit code 1 on failure.
int main(int argumentCount, char** arguments) {
    std::vector<std::string_view> wanted(arguments + 1, arguments + argumentCount);

    // Files register in no fixed order, so sort for the same order every run.
    std::vector<test::Test> tests = test::allTests();
    std::ranges::sort(tests, {}, [](const test::Test& test) { return std::pair(test.file, test.line); });

    int run = 0;
    int failed = 0;
    for (const test::Test& test : tests) {
        if (!test::isWanted(test, wanted)) {
            continue;
        }
        run++;
        test::Outcome outcome = test::runTest(test);
        if (outcome.failures.empty()) {
            continue;
        }
        failed++;
        test::print(std::format("FAILED {}\n", test.name));
        for (const std::string& failure : outcome.failures) {
            test::print(std::format("  {}\n", failure));
        }
    }

    // A filter that matches nothing is a typo, not a pass.
    if (run == 0) {
        test::print("No test matches.\n");
        return 1;
    }
    test::print(std::format("{} tests, {} failed\n", run, failed));
    return failed == 0 ? 0 : 1;
}
