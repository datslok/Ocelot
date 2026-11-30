#include "test.h"
#include "token_lines.h"

#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// html5lib-tests' tokenizer tests (https://github.com/html5lib/html5lib-tests/tree/master/tokenizer), turned into
// lines by tools/convert_tokenizer_tests.py: each test's input tokenized from its initial state, its tokens and parse
// errors (code, line, column) compared with the expected ones. Each input is also fed in pieces of 1, 2 and 3 code
// units (Servo splits its runs too), so a tokenizer that cannot stop and resume anywhere fails. Tests that need what
// later substeps build (ROADMAP.md) are counted and left out: the CDATA initial state (substep 3c).

namespace {

constexpr std::string_view convertedPath = "build/third_party/html5lib_tokenizer/tests.txt";

struct TokenizerTest {
    std::string name;
    std::u16string input;
    std::vector<std::string> states;
    std::u16string lastStartTagName;
    std::vector<std::string> expectedTokens;
    std::vector<std::string> expectedErrors;
};

std::vector<std::string_view> splitLines(std::string_view text) {
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

std::string_view afterWord(std::string_view line, std::string_view word) {
    return line.substr(word.size() + 1);
}

std::vector<TokenizerTest> readTests(const std::string& text) {
    std::vector<TokenizerTest> tests;
    for (const std::string_view line : splitLines(text)) {
        if (line.starts_with("test ")) {
            tests.push_back({.name = std::string(afterWord(line, "test")),
                             .input = {},
                             .states = {},
                             .lastStartTagName = {},
                             .expectedTokens = {},
                             .expectedErrors = {}});
            continue;
        }
        REQUIRE(!tests.empty());
        TokenizerTest& current = tests.back();
        if (line.starts_with("input ")) {
            current.input = test::unquoted(afterWord(line, "input"));
        } else if (line.starts_with("state ")) {
            current.states.emplace_back(afterWord(line, "state"));
        } else if (line.starts_with("lastStartTag ")) {
            current.lastStartTagName = test::unquoted(afterWord(line, "lastStartTag"));
        } else if (line.starts_with("token ")) {
            current.expectedTokens.emplace_back(line);
        } else if (line.starts_with("error ")) {
            current.expectedErrors.emplace_back(line);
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

// The piece lengths each input is also fed in; 0 is the whole input at once.
constexpr std::size_t pieceLengths[] = {0, 1, 2, 3};

// tools/convert_tokenizer_tests.py's names for the initial states; none for those later substeps build.
std::optional<html::State> initialState(std::string_view name) {
    if (name == "data") {
        return html::State::data;
    }
    if (name == "rcdata") {
        return html::State::rcdata;
    }
    if (name == "rawtext") {
        return html::State::rawtext;
    }
    if (name == "scriptData") {
        return html::State::scriptData;
    }
    if (name == "plaintext") {
        return html::State::plaintext;
    }
    return std::nullopt;
}

} // namespace

TEST(html5libTokenizerTests) {
    const std::vector<TokenizerTest> tests = readTests(test::readSourceFile(std::string(convertedPath)));
    CHECK_EQUAL(tests.size(), 6820U);
    std::size_t runs = 0;
    std::size_t waiting = 0;
    for (const TokenizerTest& current : tests) {
        for (const std::string& stateName : current.states) {
            const std::optional<html::State> state = initialState(stateName);
            if (!state) {
                ++waiting;
                continue;
            }
            ++runs;
            const test::TokenizerStart start = {.state = *state, .lastStartTagName = current.lastStartTagName};
            const std::string expected = joined(current.expectedTokens) + joined(current.expectedErrors);
            for (const std::size_t pieceLength : pieceLengths) {
                const test::TokenizerRun run = test::tokenizeText(current.input, pieceLength, start);
                const std::string heading = std::format("{} in pieces of {}\n", current.name, pieceLength);
                CHECK_EQUAL(heading + joined(run.tokens) + joined(run.errors), heading + expected);
            }
        }
    }
    // The split between what runs now and what waits for substep 3: both counts change as they land.
    CHECK_EQUAL(runs + waiting, 7046U);
    CHECK_EQUAL(runs, 6990U);
}
