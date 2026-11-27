#include "test.h"
#include "unicode_checks.h"

#include "unicode/canonical_combining_class.h"
#include "unicode/default_ignorable_code_point.h"
#include "unicode/east_asian_width.h"
#include "unicode/extended_pictographic.h"
#include "unicode/general_category.h"
#include "unicode/line_break.h"

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The four phase 1 tables, each checked at every code point against the UCD file it was generated from, read again
// here (tests/unicode_checks.h); then a few characters whose values the specs name, so a file read wrong the same
// way twice is caught too.

namespace {

void checkEveryCodePoint(const unicode::CodePointTrie& trie, const std::vector<std::uint8_t>& expected) {
    const test::Mismatches mismatches = test::compareEveryCodePoint(trie, expected);
    CHECK_EQUAL(mismatches.count, 0);
    CHECK_EQUAL(mismatches.first, char32_t{0});
    CHECK_EQUAL(test::trieLayoutProblem(trie), std::string());
}

std::vector<std::uint8_t> valuesOf(std::string_view file, std::span<const std::string_view> names) {
    return test::ucdValues(test::readSourceFile(std::string("build/third_party/UCD/") + std::string(file)), names);
}

} // namespace

TEST(lineBreakEveryCodePoint) {
    checkEveryCodePoint(unicode::lineBreakTrie, valuesOf("LineBreak.txt", unicode::lineBreakNames));
}

TEST(eastAsianWidthEveryCodePoint) {
    checkEveryCodePoint(unicode::eastAsianWidthTrie, valuesOf("EastAsianWidth.txt", unicode::eastAsianWidthNames));
}

// DerivedGeneralCategory.txt lists every code point itself, with no @missing line: none may be left unlisted.
TEST(generalCategoryEveryCodePoint) {
    const std::vector<std::uint8_t> expected =
        valuesOf("extracted/DerivedGeneralCategory.txt", unicode::generalCategoryNames);
    CHECK_EQUAL(std::ranges::count(expected, test::unlisted), 0);
    checkEveryCodePoint(unicode::generalCategoryTrie, expected);
}

// Its @missing line names Not_Reordered, class 0 (PropertyValueAliases.txt: "ccc; 0; NR; Not_Reordered").
TEST(canonicalCombiningClassEveryCodePoint) {
    const std::string text = test::readSourceFile("build/third_party/UCD/extracted/DerivedCombiningClass.txt");
    checkEveryCodePoint(unicode::canonicalCombiningClassTrie, test::ucdNumbers(text, "Not_Reordered", 0));
}

// UAX #44's classes (https://www.unicode.org/reports/tr44/#Canonical_Combining_Class_Values): letters and unassigned
// code points 0, COMBINING ACUTE ACCENT Above (230), COMBINING GRAVE ACCENT BELOW Below (220), HEBREW POINT SHEVA 10,
// COMBINING GRAPHEME JOINER 0.
TEST(canonicalCombiningClassKnownCharacters) {
    CHECK_EQUAL(unicode::canonicalCombiningClass(U'A'), 0);
    CHECK_EQUAL(unicode::canonicalCombiningClass(0x0378), 0);
    CHECK_EQUAL(unicode::canonicalCombiningClass(0x0301), 230);
    CHECK_EQUAL(unicode::canonicalCombiningClass(0x0316), 220);
    CHECK_EQUAL(unicode::canonicalCombiningClass(0x05B0), 10);
    CHECK_EQUAL(unicode::canonicalCombiningClass(0x034F), 0);
}

TEST(extendedPictographicEveryCodePoint) {
    const std::string text = test::readSourceFile("build/third_party/UCD/emoji/emoji-data.txt");
    checkEveryCodePoint(unicode::extendedPictographicTrie, test::ucdBinaryValues(text, "Extended_Pictographic"));
}

// UAX #14 classes (https://www.unicode.org/reports/tr14/#Table1). Unicode 18.0 moved SOFT HYPHEN from BA to HH and
// EN DASH from HH to BA; unassigned code points in the currency block default to PR, in planes 2 and 3 to ID.
TEST(lineBreakKnownCharacters) {
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(U'A')), std::string_view("AL"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(U'\u00AD')), std::string_view("HH"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(U'\u2013')), std::string_view("BA"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(U'\u2014')), std::string_view("B2"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(U'\u4E00')), std::string_view("ID"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(U'\U0001F466')), std::string_view("EB"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(0x20C1)), std::string_view("PR"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(0x3FFFD)), std::string_view("ID"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(U'\U000E0001')), std::string_view("CM"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(0x0378)), std::string_view("XX"));
    CHECK_EQUAL(unicode::nameOf(unicode::lineBreak(0x10FFFF)), std::string_view("XX"));
}

// UAX #11 (https://www.unicode.org/reports/tr11/): Latin letters narrow, CJK and emoji wide, SOFT HYPHEN ambiguous.
TEST(eastAsianWidthKnownCharacters) {
    CHECK_EQUAL(unicode::nameOf(unicode::eastAsianWidth(U'A')), std::string_view("Na"));
    CHECK_EQUAL(unicode::nameOf(unicode::eastAsianWidth(U'\u00AD')), std::string_view("A"));
    CHECK_EQUAL(unicode::nameOf(unicode::eastAsianWidth(U'\u4E00')), std::string_view("W"));
    CHECK_EQUAL(unicode::nameOf(unicode::eastAsianWidth(U'\U0001F600')), std::string_view("W"));
    CHECK_EQUAL(unicode::nameOf(unicode::eastAsianWidth(U'\U000E0001')), std::string_view("N"));
}

TEST(generalCategoryKnownCharacters) {
    CHECK_EQUAL(unicode::nameOf(unicode::generalCategory(U'A')), std::string_view("Lu"));
    CHECK_EQUAL(unicode::nameOf(unicode::generalCategory(U'\u00AD')), std::string_view("Cf"));
    CHECK_EQUAL(unicode::nameOf(unicode::generalCategory(U'\u2010')), std::string_view("Pd"));
    CHECK_EQUAL(unicode::nameOf(unicode::generalCategory(U'\u4E00')), std::string_view("Lo"));
    CHECK_EQUAL(unicode::nameOf(unicode::generalCategory(0x0378)), std::string_view("Cn"));
}

// UTS #51 (https://www.unicode.org/reports/tr51/#Emoji_Properties): Extended_Pictographic covers emoji, © and the
// reserved U+1FC00..U+1FFFD set aside for future ones, not letters; # is Emoji (a keycap's base) but not pictographic.
TEST(extendedPictographicKnownCharacters) {
    CHECK(!unicode::isExtendedPictographic(U'#'));
    CHECK(unicode::isExtendedPictographic(U'\u00A9'));
    CHECK(unicode::isExtendedPictographic(U'\U0001F600'));
    CHECK(unicode::isExtendedPictographic(0x1FFFD));
    CHECK(!unicode::isExtendedPictographic(U'A'));
    CHECK(!unicode::isExtendedPictographic(U'\u4E00'));
}

// DerivedCoreProperties.txt: the soft hyphen, zero-width space, joiners and marks, variation selectors and the
// reserved E0000..E0FFF are default-ignorable; the space, letters and a visible format-like character are not. Read
// from its binary lines only, past the file's enumerated InCB lines.
TEST(defaultIgnorableKnownCharacters) {
    for (char32_t ignorable :
         {0x00ADu, 0x034Fu, 0x115Fu, 0x200Bu, 0x200Du, 0x2065u, 0xFE0Fu, 0xFEFFu, 0xE0000u, 0xE0FFFu}) {
        CHECK(unicode::isDefaultIgnorableCodePoint(ignorable));
    }
    for (char32_t visible : {0x0020u, 0x0041u, 0x00ACu, 0x00AEu, 0x0915u, 0x2010u, 0x1D172u, 0xE1000u}) {
        CHECK(!unicode::isDefaultIgnorableCodePoint(visible));
    }
}
