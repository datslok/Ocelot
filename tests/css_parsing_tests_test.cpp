#include "css_token_lines.h"
#include "quoted.h"
#include "test.h"

#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <vector>

// css-parsing-tests (https://github.com/CourtBouillon/css-parsing-tests), turned into lines by
// tools/convert_css_parsing_tests.py: each input's component values compared with the expected ones, with today's
// draft where it differs from the 2021 one the tests follow (the converter's notes).

namespace {

constexpr std::string_view convertedPath = "build/third_party/css_parsing_tests/tests.txt";

struct ParsingTest {
    std::string name;
    std::u16string input;
    css::UnicodeRanges ranges = css::UnicodeRanges::notAllowed;
    std::vector<std::string> expected;
};

std::string_view afterWord(std::string_view line, std::string_view word) {
    return line.substr(word.size() + 1);
}

std::vector<ParsingTest> readTests(std::string_view text) {
    std::vector<ParsingTest> tests;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        const std::string_view line = text.substr(start, end - start);
        start = end + 1;
        if (line.starts_with("test ")) {
            tests.push_back({.name = std::string(afterWord(line, "test")),
                             .input = {},
                             .ranges = css::UnicodeRanges::notAllowed,
                             .expected = {}});
            continue;
        }
        REQUIRE(!tests.empty());
        ParsingTest& current = tests.back();
        if (line.starts_with("input ")) {
            current.input = test::unquoted(afterWord(line, "input"));
        } else if (line == "unicodeRanges") {
            current.ranges = css::UnicodeRanges::allowed;
        } else if (line.starts_with("expect ")) {
            current.expected.emplace_back(afterWord(line, "expect"));
        }
    }
    return tests;
}

std::string joined(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) {
        text += line + "\n";
    }
    return text;
}

} // namespace

TEST(cssParsingTestsComponentValueLists) {
    const std::vector<ParsingTest> tests = readTests(test::readSourceFile(std::string(convertedPath)));
    CHECK_EQUAL(tests.size(), 50U);
    for (const ParsingTest& current : tests) {
        const std::string heading = current.name + "\n";
        CHECK_EQUAL(heading + joined(test::componentValueLines(current.input, current.ranges)),
                    heading + joined(current.expected));
    }
}
