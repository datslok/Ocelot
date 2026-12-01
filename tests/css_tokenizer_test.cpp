#include "css_token_lines.h"
#include "test.h"

#include "css/preprocess.h"
#include "css/tokenizer.h"

#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

// The CSS tokenizer (https://drafts.csswg.org/css-syntax-3/#tokenization) where css-parsing-tests says nothing or
// follows the 2021 draft: preprocessing, unicode ranges off by default, today's non-ASCII ident code points, values
// read on request, numbers' edges and rewinding (docs/research/CSS_SYNTAX.md).

namespace {

using Lines = std::vector<std::string>;

Lines tokens(const std::u16string& text, css::UnicodeRanges ranges = css::UnicodeRanges::notAllowed) {
    return test::componentValueLines(text, ranges);
}

// Text with one code unit, given by number, between before and after.
std::u16string around(const char16_t* before, char16_t unit, const char16_t* after) {
    return before + std::u16string(1, unit) + after;
}

} // namespace

TEST(cssPreprocessingNormalizesNewlines) {
    // https://drafts.csswg.org/css-syntax-3/#input-preprocessing: CR LF, lone CR and FF are each one LF.
    CHECK_EQUAL(css::preprocess(u"a\r\nb\rc\fd\n\re"), std::u16string(u"a\nb\nc\nd\n\ne"));
}

TEST(cssPreprocessingReplacesNulAndLoneSurrogates) {
    const std::u16string text = {u'a', 0, u'b', 0xD800, u'c', 0xDC00, 0xD83D, 0xDE00};
    const std::u16string expected = {u'a', 0xFFFD, u'b', 0xFFFD, u'c', 0xFFFD, 0xD83D, 0xDE00};
    CHECK_EQUAL(css::preprocess(text), expected);
}

TEST(cssUnicodeRangesOnlyWhenAllowed) {
    // https://drafts.csswg.org/css-syntax-3/#consume-token: unicode ranges allowed defaults to false.
    CHECK_EQUAL(tokens(u"u+1"), (Lines{"ident \"u\"", "number \"+1\" 1 integer"}));
    CHECK_EQUAL(tokens(u"u+1", css::UnicodeRanges::allowed), (Lines{"unicode-range 1 1"}));
}

TEST(cssUnicodeRangeValues) {
    const css::UnicodeRanges allowed = css::UnicodeRanges::allowed;
    CHECK_EQUAL(tokens(u"U+4??", allowed), (Lines{"unicode-range 1024 1279"}));
    CHECK_EQUAL(tokens(u"u+0-7F", allowed), (Lines{"unicode-range 0 127"}));
    // Six hex digits at most: the seventh starts a number.
    CHECK_EQUAL(tokens(u"U+1234567", allowed), (Lines{"unicode-range 1193046 1193046", "number \"7\" 7 integer"}));
}

TEST(cssNonAsciiIdentCodePointsAreTodaysList) {
    // https://drafts.csswg.org/css-syntax-3/#non-ascii-ident-code-point: U+00B7 and U+200D are in, U+0080 and U+00D7
    // are not (the 2021 draft took every code point past ASCII).
    CHECK_EQUAL(tokens(around(u"", 0xB7, u"a")), (Lines{"ident \"\\u00B7a\""}));
    CHECK_EQUAL(tokens(around(u"a", 0x200D, u"")), (Lines{"ident \"a\\u200D\""}));
    CHECK_EQUAL(tokens(around(u"a", 0x80, u"")), (Lines{"ident \"a\"", "delim \"\\u0080\""}));
    CHECK_EQUAL(tokens(around(u"a", 0xD7, u"b")), (Lines{"ident \"a\"", "delim \"\\u00D7\"", "ident \"b\""}));
}

TEST(cssCodePointsPastBmpAreIdentCodePoints) {
    const std::u16string text = {0xD83D, 0xDE00, u'x'};
    CHECK_EQUAL(tokens(text), (Lines{"ident \"\\uD83D\\uDE00x\""}));
}

TEST(cssEscapesDecodeToCodePoints) {
    CHECK_EQUAL(tokens(u"a\\62 c"), (Lines{"ident \"abc\""}));
    // Past U+FFFF, a surrogate pair; zero and past U+10FFFF, U+FFFD.
    CHECK_EQUAL(tokens(u"\\1F600"), (Lines{"ident \"\\uD83D\\uDE00\""}));
    CHECK_EQUAL(tokens(u"\\0 \\110000"), (Lines{"ident \"\\uFFFD\\uFFFD\""}));
    // An escaped code point past U+FFFF written as itself stays whole.
    const std::u16string text = {u'\\', 0xD83D, 0xDE00};
    CHECK_EQUAL(tokens(text), (Lines{"ident \"\\uD83D\\uDE00\""}));
}

TEST(cssEscapedFlag) {
    const std::u16string text = u"abc a\\62 c 'a\\\nb'";
    css::Tokenizer tokenizer(text);
    const css::Token plain = tokenizer.next();
    tokenizer.next();
    const css::Token escaped = tokenizer.next();
    tokenizer.next();
    const css::Token continued = tokenizer.next();
    CHECK(!plain.has(css::TokenFlag::escaped));
    CHECK(escaped.has(css::TokenFlag::escaped));
    CHECK(continued.has(css::TokenFlag::escaped));
    CHECK_EQUAL(tokenizer.value(continued), std::u16string(u"ab"));
}

TEST(cssUrlNamedWithEscapesOrCapitals) {
    // https://drafts.csswg.org/css-syntax-3/#consume-ident-like-token: "url" matched ASCII case-insensitively, on
    // the decoded name.
    CHECK_EQUAL(tokens(u"\\75 rl(a)"), (Lines{"url \"a\""}));
    CHECK_EQUAL(tokens(u"URL(  a  )"), (Lines{"url \"a\""}));
    CHECK_EQUAL(tokens(u"url( 'a')"), (Lines{"function \"url\"", "  whitespace", "  string \"a\""}));
}

TEST(cssBadUrlRemnantsSkipEscapes) {
    // https://drafts.csswg.org/css-syntax-3/#consume-remnants-of-bad-url: an escaped ) does not end it.
    CHECK_EQUAL(tokens(u"url(a b\\)c) d"), (Lines{"bad-url", "whitespace", "ident \"d\""}));
}

TEST(cssValueIsIgnoresAsciiCase) {
    const std::u16string text = u"Red \\52 ed @MEDIA";
    css::Tokenizer tokenizer(text);
    const css::Token plain = tokenizer.next();
    tokenizer.next();
    const css::Token escaped = tokenizer.next();
    tokenizer.next();
    const css::Token atKeyword = tokenizer.next();
    CHECK(tokenizer.valueIs(plain, u"red"));
    CHECK(tokenizer.valueIs(escaped, u"red"));
    CHECK(tokenizer.valueIs(atKeyword, u"media"));
    CHECK(!tokenizer.valueIs(plain, u"re"));
}

TEST(cssNumericValues) {
    CHECK_EQUAL(tokens(u"1e3 +.5 -2E-1"),
                (Lines{"number \"1e3\" 1000 number", "whitespace", "number \"+.5\" 0.5 number", "whitespace",
                       "number \"-2E-1\" -0.2 number"}));
    CHECK_EQUAL(tokens(u"10% 1.0px"),
                (Lines{"percentage \"10\" 10 integer", "whitespace", "dimension \"1.0\" 1 number \"px\""}));
    // An "e" not followed by digits starts the unit.
    CHECK_EQUAL(tokens(u"1em 1e+x"), (Lines{"dimension \"1\" 1 integer \"em\"", "whitespace",
                                            "dimension \"1\" 1 integer \"e\"", "delim \"+\"", "ident \"x\""}));
}

TEST(cssNumbersPastADoubleAreInfiniteOrZero) {
    const std::u16string text = u"1e999 -1e999 1e-999";
    css::Tokenizer tokenizer(text);
    const css::Token large = tokenizer.next();
    tokenizer.next();
    const css::Token negative = tokenizer.next();
    tokenizer.next();
    const css::Token tiny = tokenizer.next();
    CHECK(std::isinf(tokenizer.numericValue(large)) && tokenizer.numericValue(large) > 0);
    CHECK(std::isinf(tokenizer.numericValue(negative)) && tokenizer.numericValue(negative) < 0);
    CHECK_EQUAL(tokenizer.numericValue(tiny), 0.0);
}

TEST(cssTokenizerRewinds) {
    // A parser's mark is an offset: rewinding to it gives the same tokens again.
    const std::u16string text = u"a b";
    css::Tokenizer tokenizer(text);
    tokenizer.next();
    const std::size_t mark = tokenizer.offset();
    const css::Token first = tokenizer.next();
    tokenizer.next();
    CHECK_EQUAL(tokenizer.next().type, css::TokenType::endOfFile);
    tokenizer.rewindTo(mark);
    const css::Token again = tokenizer.next();
    CHECK_EQUAL(again.type, first.type);
    CHECK_EQUAL(again.start, first.start);
    CHECK_EQUAL(again.end, first.end);
    bool refused = false;
    try {
        tokenizer.rewindTo(text.size() + 1);
    } catch (const std::out_of_range&) {
        refused = true;
    }
    CHECK(refused);
}

TEST(cssEndOfFileRepeats) {
    css::Tokenizer tokenizer(u"");
    CHECK_EQUAL(tokenizer.next().type, css::TokenType::endOfFile);
    CHECK_EQUAL(tokenizer.next().type, css::TokenType::endOfFile);
}
