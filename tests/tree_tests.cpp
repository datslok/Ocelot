#include "tree_tests.h"

#include <algorithm>
#include <format>
#include <set>

namespace test {

namespace {

enum class Section { none, data, errors, fragmentContext, document, description };

// The text's lines without their newlines; a final newline ends the last line rather than starting an empty one.
// Only \n splits: three files hold carriage returns inside their data.
std::vector<std::string_view> splitLines(std::string_view text) {
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

// A test starts at #data, or at WPT's #description before it, opening the file or after a blank line. Inside a
// test's expected tree, a text holding a blank line is followed by another tree line, never by #data.
bool startsTest(const std::vector<std::string_view>& lines, std::size_t index) {
    const bool atHeading = lines[index] == "#data" || lines[index] == "#description";
    return atHeading && (index == 0 || lines[index - 1].empty());
}

// The blank line between two tests, or at the end of the file, which belongs to neither.
bool isSeparator(const std::vector<std::string_view>& lines, std::size_t index) {
    return lines[index].empty() && (index + 1 == lines.size() || startsTest(lines, index + 1));
}

std::optional<Section> headingOf(std::string_view line) {
    if (line == "#data") {
        return Section::data;
    }
    if (line == "#errors" || line == "#new-errors") {
        return Section::errors;
    }
    if (line == "#document-fragment") {
        return Section::fragmentContext;
    }
    if (line == "#document") {
        return Section::document;
    }
    if (line == "#description") {
        return Section::description;
    }
    if (line == "#script-on" || line == "#script-off") {
        return Section::none;
    }
    return std::nullopt;
}

void addLine(TreeTest& test, Section section, std::string_view line, bool& dataStarted) {
    if (section == Section::data) {
        if (dataStarted) {
            test.data += '\n';
        }
        test.data += line;
        dataStarted = true;
    } else if (section == Section::fragmentContext) {
        test.fragmentContext = std::string(line);
    } else if (section == Section::document) {
        test.document += line;
        test.document += '\n';
    }
}

} // namespace

std::vector<TreeTest> readTreeTests(std::string_view text) {
    const std::vector<std::string_view> lines = splitLines(text);
    std::vector<TreeTest> tests;
    Section section = Section::none;
    bool dataStarted = false;
    for (std::size_t index = 0; index < lines.size(); ++index) {
        const std::string_view line = lines[index];
        if (startsTest(lines, index)) {
            tests.push_back({.number = tests.size() + 1, .data = {}, .fragmentContext = {}, .document = {}});
            section = Section::none;
            dataStarted = false;
        }
        if (tests.empty() || isSeparator(lines, index)) {
            continue;
        }
        TreeTest& test = tests.back();
        // The expected tree is the last section; its text lines may start with anything, headings included.
        const std::optional<Section> heading = section == Section::document ? std::nullopt : headingOf(line);
        if (!heading) {
            addLine(test, section, line, dataStarted);
            continue;
        }
        section = *heading;
        if (line == "#script-on") {
            test.scripting = Scripting::on;
        } else if (line == "#script-off") {
            test.scripting = Scripting::off;
        }
    }
    return tests;
}

std::vector<bool> scriptingRuns(Scripting scripting) {
    if (scripting == Scripting::on) {
        return {true};
    }
    if (scripting == Scripting::off) {
        return {false};
    }
    return {false, true};
}

std::string runName(std::string_view file, std::size_t number, bool scripting) {
    return std::format("{} {} {}", file, number, scripting ? "script-on" : "script-off");
}

std::vector<std::string> listDifferences(const std::vector<std::string>& passing,
                                         const std::vector<std::string>& listed) {
    const std::set<std::string> passed(passing.begin(), passing.end());
    const std::set<std::string> expected(listed.begin(), listed.end());
    std::vector<std::string> differences;
    for (const std::string& run : expected) {
        if (!passed.contains(run)) {
            differences.push_back("now fails: " + run);
        }
    }
    for (const std::string& run : passed) {
        if (!expected.contains(run)) {
            differences.push_back("passes, not listed: " + run);
        }
    }
    return differences;
}

} // namespace test
