#pragma once

#include "unicode/code_point_trie.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Checks of the generated Unicode tables: the UCD's range files read apart from tools/generate_unicode.py, so each
// table is checked against a second reading of the same files, and the trie's layout checked to be safe to read.
namespace test {

inline constexpr char32_t codePointLimit = 0x110000;

// The value of a code point the file does not list, so a file meant to list every one is checked to.
inline constexpr std::uint8_t unlisted = 0xFF;

// Every code point's value in a "first..last ; Value" file, the number of a value being its place in names. The
// UCD's @missing lines come before its data lines, and each line overrides the ones above it (UAX #44 §4.2.10), so
// they are read in file order. Throws on a value not in names or a line that is not a range.
std::vector<std::uint8_t> ucdValues(std::string_view text, std::span<const std::string_view> names);

// Every code point's number in a numeric property's file, as DerivedCombiningClass.txt: each line's value a decimal
// number, but missingName (its @missing line's) read as missingNumber. Read as ucdValues reads; throws on a value that
// is neither.
std::vector<std::uint8_t> ucdNumbers(std::string_view text, std::string_view missingName, std::uint8_t missingNumber);

// One binary property of a file naming several, as emoji-data.txt: 1 where a line names it, 0 elsewhere.
std::vector<std::uint8_t> ucdBinaryValues(std::string_view text, std::string_view property);

// Where a trie and the expected values differ: how many code points, and the first.
struct Mismatches {
    int count = 0;
    char32_t first = 0;
};

Mismatches compareEveryCodePoint(const unicode::CodePointTrie& trie, const std::vector<std::uint8_t>& expected);

// What makes get() unsafe for some code point, or "" when nothing does: every offset the lookup can follow must stay
// inside its array, the BMP's index be whole, and highStart not pass the last code point.
std::string trieLayoutProblem(const unicode::CodePointTrie& trie);

} // namespace test
