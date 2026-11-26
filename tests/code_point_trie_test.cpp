#include "test.h"
#include "unicode_checks.h"

#include "tests/unicode_test_values.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The trie generated from tests/data/unicode_test_values.txt, whose ranges sit on each side of the boundaries the
// lookup changes at (docs/architecture/unicode.md, Tests).
TEST(codePointTrieEveryCodePoint) {
    const std::vector<std::uint8_t> expected =
        test::ucdValues(test::readSourceFile("tests/data/unicode_test_values.txt"), unicode::unicodeTestValuesNames);
    const test::Mismatches mismatches = test::compareEveryCodePoint(unicode::unicodeTestValuesTrie, expected);
    CHECK_EQUAL(mismatches.count, 0);
    CHECK_EQUAL(mismatches.first, char32_t{0});
}

// A number from a page may be anything: past U+10FFFF it reads U+10FFFF's value, never outside the arrays.
TEST(codePointTriePastTheLastCodePoint) {
    CHECK_EQUAL(unicode::nameOf(unicode::unicodeTestValues(0x10FFFF)), std::string_view("Last"));
    CHECK_EQUAL(unicode::nameOf(unicode::unicodeTestValues(0x110000)), std::string_view("Last"));
    CHECK_EQUAL(unicode::nameOf(unicode::unicodeTestValues(0xFFFFFFFF)), std::string_view("Last"));
}

// The enum and the names follow the file: its first @missing value is 0, the rest in the order first named.
TEST(codePointTrieValueNames) {
    CHECK_EQUAL(static_cast<int>(unicode::UnicodeTestValues::Other), 0);
    CHECK_EQUAL(unicode::unicodeTestValuesNames[1], std::string_view("Wide"));
    CHECK_EQUAL(unicode::unicodeTestValuesNames.size(), 8u);
}

TEST(codePointTrieOffsetsInBounds) {
    CHECK_EQUAL(test::trieLayoutProblem(unicode::unicodeTestValuesTrie), std::string());
}
