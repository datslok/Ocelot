#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// WPT's tree construction tests (html/syntax/parsing/resources/*.dat, the format in that folder's README.md), read
// for tests/wpt_tree_test.cpp. Their errors are skipped: tree construction errors have no codes, so only their count
// could be checked, and the tree builder reports none yet.

namespace test {

// The test's scripting flag: #script-on, #script-off, or neither, run both ways.
enum class Scripting { both, on, off };

struct TreeTest {
    // From 1, in its file.
    std::size_t number = 0;
    std::string data;
    // #document-fragment's context element: "td", or "svg path" and "math mi" outside HTML.
    std::optional<std::string> fragmentContext;
    Scripting scripting = Scripting::both;
    // The expected tree, each line ending in a newline as dom::printTree writes it.
    std::string document;
};

std::vector<TreeTest> readTreeTests(std::string_view text);

// The scripting flags a test runs with: off then on for both.
std::vector<bool> scriptingRuns(Scripting scripting);

// A run's line in the list of passing runs: "<file> <number> script-on", or script-off.
std::string runName(std::string_view file, std::size_t number, bool scripting);

// A line for each difference between the runs that passed and the listed ones, sorted: "now fails: <run>" for a
// listed run that failed, "passes, not listed: <run>" for one the list lacks.
std::vector<std::string> listDifferences(const std::vector<std::string>& passing,
                                         const std::vector<std::string>& listed);

} // namespace test
