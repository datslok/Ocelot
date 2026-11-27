#include "test.h"

#include "unicode/line_break.h"
#include "unicode/line_breaker.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The line breaker over UTF-16: every line of Unicode's LineBreakTest.txt, then what the file does not show: which
// breaks are mandatory, surrogates paired and lone, empty text, and a machine that stalls.

namespace {

using unicode::BreakOpportunity;
using unicode::LineBreaker;

struct Breaks {
    std::vector<std::size_t> positions;
    std::vector<bool> mandatory;
};

Breaks breaksOf(std::u16string_view text) {
    LineBreaker breaker(text);
    Breaks found;
    while (const std::optional<BreakOpportunity> opportunity = breaker.next()) {
        found.positions.push_back(opportunity->position);
        found.mandatory.push_back(opportunity->mandatory);
    }
    return found;
}

std::string listed(const std::vector<std::size_t>& positions) {
    std::string text;
    for (const std::size_t position : positions) {
        text += std::format("{} ", position);
    }
    return text;
}

void appendUtf16(std::u16string& text, char32_t codePoint) {
    if (codePoint < 0x10000) {
        text.push_back(static_cast<char16_t>(codePoint));
        return;
    }
    const char32_t offset = codePoint - 0x10000;
    text.push_back(static_cast<char16_t>(0xD800 + (offset >> 10)));
    text.push_back(static_cast<char16_t>(0xDC00 + (offset & 0x3FF)));
}

bool isHighSurrogate(char16_t unit) {
    return unit >= 0xD800 && unit <= 0xDBFF;
}

bool isLowSurrogate(char16_t unit) {
    return unit >= 0xDC00 && unit <= 0xDFFF;
}

// Whether a break at position must be mandatory, from Line_Break alone (not the machine): LB3 at the end, LB4 and LB5
// after BK, CR, LF and NL. A break never falls between CR and LF (LB5), so after CR it is always one.
bool mandatoryAt(std::u16string_view text, std::size_t position) {
    if (position == text.size()) {
        return true;
    }
    if (position == 0 || isLowSurrogate(text[position - 1])) {
        return false;
    }
    using enum unicode::LineBreak;
    const unicode::LineBreak before = unicode::lineBreak(text[position - 1]);
    return before == BK || before == CR || before == LF || before == NL;
}

// One line of LineBreakTest.txt: "× 0041 ÷ 0020 × ..." as UTF-16 and the UTF-16 offsets of its ÷ marks.
struct TestLine {
    std::u16string text;
    std::vector<std::size_t> breaks;
};

TestLine parseTestLine(std::string_view line) {
    constexpr std::string_view breakMark = "\xC3\xB7";
    constexpr std::string_view keepMark = "\xC3\x97";
    TestLine parsed;
    std::string_view rest = line.substr(0, line.find('#'));
    while (!rest.empty()) {
        const auto start = rest.find_first_not_of(" \t");
        if (start == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(start);
        const auto end = std::min(rest.find_first_of(" \t"), rest.size());
        const std::string_view token = rest.substr(0, end);
        rest.remove_prefix(end);
        if (token == breakMark) {
            parsed.breaks.push_back(parsed.text.size());
        } else if (token != keepMark) {
            std::uint32_t codePoint = 0;
            std::from_chars(token.data(), token.data() + token.size(), codePoint, 16);
            appendUtf16(parsed.text, codePoint);
        }
    }
    // The file marks sot with ×, and the paper's breaker never reports a break before the first character (LB2).
    if (!parsed.breaks.empty() && parsed.breaks.front() == 0) {
        parsed.breaks.erase(parsed.breaks.begin());
    }
    return parsed;
}

} // namespace

// Every line of LineBreakTest.txt (Unicode 18.0): the breaks found must be exactly the ÷ marks, none inside a
// surrogate pair, each mandatory exactly where LB3 to LB5 say, and the machine must never stall on Unicode's text.
TEST(lineBreakerEveryLineOfTheTest) {
    const std::string file = test::readSourceFile("build/third_party/UCD/auxiliary/LineBreakTest.txt");
    std::string_view rest = file;
    int lines = 0;
    int failures = 0;
    for (int number = 1; !rest.empty(); ++number) {
        const auto end = std::min(rest.find('\n'), rest.size());
        const std::string_view line = rest.substr(0, end);
        rest.remove_prefix(std::min(end + 1, rest.size()));
        if (line.empty() || line.starts_with('#')) {
            continue;
        }
        ++lines;
        const TestLine expected = parseTestLine(line);
        LineBreaker breaker(expected.text);
        std::vector<std::size_t> found;
        bool mandatoryWrong = false;
        while (const std::optional<BreakOpportunity> opportunity = breaker.next()) {
            found.push_back(opportunity->position);
            mandatoryWrong =
                mandatoryWrong || opportunity->mandatory != mandatoryAt(expected.text, opportunity->position);
        }
        bool insidePair = false;
        for (const std::size_t position : found) {
            insidePair =
                insidePair || (position > 0 && position < expected.text.size() &&
                               isHighSurrogate(expected.text[position - 1]) && isLowSurrogate(expected.text[position]));
        }
        if (found != expected.breaks || insidePair || mandatoryWrong || breaker.stallCount() != 0) {
            // The first few in full, with the file's own comment naming the rules: enough to find the cause.
            if (++failures <= 5) {
                CHECK_EQUAL(std::format("line {}: {}", number, listed(found)),
                            std::format("line {}: {}{}", number, listed(expected.breaks), line));
            }
        }
    }
    CHECK_EQUAL(failures, 0);
    CHECK_EQUAL(lines, 19346);
}

// LB4 and LB5: after BK (U+2028), CR LF, LF and NEL a break is mandatory; LB3: so is the end. After a space it is only
// allowed (LB18), and CR × LF keeps them together.
TEST(lineBreakerMandatoryBreaks) {
    const Breaks lineFeed = breaksOf(u"a\nb");
    CHECK_EQUAL(listed(lineFeed.positions), std::string("2 3 "));
    CHECK(lineFeed.mandatory == (std::vector<bool>{true, true}));
    const Breaks crlf = breaksOf(u"a\r\nb");
    CHECK_EQUAL(listed(crlf.positions), std::string("3 4 "));
    CHECK(crlf.mandatory == (std::vector<bool>{true, true}));
    const Breaks space = breaksOf(u"a b");
    CHECK_EQUAL(listed(space.positions), std::string("2 3 "));
    CHECK(space.mandatory == (std::vector<bool>{false, true}));
    CHECK(breaksOf(u"a\u0085b").mandatory == (std::vector<bool>{true, true}));
    CHECK(breaksOf(u"a\u2028b").mandatory == (std::vector<bool>{true, true}));
    CHECK_EQUAL(listed(breaksOf(u"a\r\rb").positions), std::string("2 3 4 "));
}

// The paper's loop runs while the last break is before the end: an empty text has no break at all.
TEST(lineBreakerEmptyAndOneCharacter) {
    CHECK(breaksOf(u"").positions.empty());
    const Breaks one = breaksOf(u"a");
    CHECK_EQUAL(listed(one.positions), std::string("1 "));
    CHECK(one.mandatory == (std::vector<bool>{true}));
}

// Characters past U+FFFF are two code units, never split: ID ÷ ID between two emoji, EB × EM keeping a skin tone on.
TEST(lineBreakerSurrogatePairs) {
    CHECK_EQUAL(listed(breaksOf(u"\U0001F600\U0001F600").positions), std::string("2 4 "));
    CHECK_EQUAL(listed(breaksOf(u"\U0001F466\U0001F3FB").positions), std::string("4 "));
    CHECK_EQUAL(listed(breaksOf(u"a \U0001F600").positions), std::string("2 4 "));
}

// A lone surrogate is read as itself: class SG, which LB1 resolves to AL, so it joins the letters beside it.
TEST(lineBreakerLoneSurrogates) {
    const std::u16string high(1, char16_t{0xD800});
    const std::u16string low(1, char16_t{0xDC00});
    CHECK_EQUAL(listed(breaksOf(high).positions), std::string("1 "));
    CHECK_EQUAL(listed(breaksOf(u"a" + high + u"b").positions), std::string("3 "));
    CHECK_EQUAL(listed(breaksOf(low + high).positions), std::string("2 "));
    CHECK_EQUAL(listed(breaksOf(u"a" + high).positions), std::string("2 "));
    CHECK_EQUAL(listed(breaksOf(high + u" b").positions), std::string("2 3 "));
}

namespace {

// A machine that stalls: from START every letter goes to a state that accepts nothing and has no transitions, so
// no break is ever remembered. Every code point is a letter: the BMP's blocks all point at one block of zeros, and
// from highStart on the value is highValue, zero.
constexpr std::array<std::uint8_t, 128> stallingSymbols{};
constexpr std::array<std::uint16_t, 1024> stallingIndex{};
const unicode::CodePointTrie stallingTrie{
    .index = stallingIndex,
    .chunks = {},
    .data = stallingSymbols,
    .highStart = 0x10000,
    .highValue = 0,
};
constexpr std::array<std::uint8_t, 4> stallingTransitions{
    1, unicode::BreakMachine::noTransition, unicode::BreakMachine::noTransition, unicode::BreakMachine::noTransition};
constexpr std::array<unicode::BreakState, 2> stallingStates{};
constexpr std::array<std::string_view, 2> stallingSymbolNames{"letter", "eot"};
constexpr std::array<std::string_view, 2> stallingStateNames{"START", "STUCK"};
const unicode::BreakMachine stallingMachine{
    .symbols = stallingTrie,
    .transitions = stallingTransitions,
    .states = stallingStates,
    .symbolNames = stallingSymbolNames,
    .stateNames = stallingStateNames,
    .lookaheadNames = {},
    .start = 0,
    .endOfText = 1,
};

} // namespace

// The user's pick: when the machine fails before any break was allowed, break after one character and go on, so no
// text can stall the breaker; each such break is counted.
TEST(lineBreakerStallBreaksAfterOneCharacter) {
    const std::u16string text = u"abc";
    LineBreaker breaker(text, stallingMachine);
    std::vector<std::size_t> found;
    while (const std::optional<BreakOpportunity> opportunity = breaker.next()) {
        found.push_back(opportunity->position);
        CHECK(!opportunity->mandatory);
    }
    CHECK_EQUAL(listed(found), std::string("1 2 3 "));
    CHECK_EQUAL(breaker.stallCount(), 3);
}

// One character is a whole surrogate pair: a stall never splits one.
TEST(lineBreakerStallKeepsSurrogatePairs) {
    const std::u16string text = u"\U0001F600a";
    LineBreaker breaker(text, stallingMachine);
    std::vector<std::size_t> found;
    while (const std::optional<BreakOpportunity> opportunity = breaker.next()) {
        found.push_back(opportunity->position);
    }
    CHECK_EQUAL(listed(found), std::string("2 3 "));
}

// After the last break, next() keeps answering nothing.
TEST(lineBreakerAfterTheEnd) {
    const std::u16string text = u"ab";
    LineBreaker breaker(text);
    CHECK(breaker.next().has_value());
    CHECK(!breaker.next().has_value());
    CHECK(!breaker.next().has_value());
}
