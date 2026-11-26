#include "test.h"

#include "tests/unicode_test_values.h"
#include "unicode/code_point_trie.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr char32_t codePointLimit = 0x110000;
constexpr std::string_view missingPrefix = "# @missing:";

std::string_view trimmed(std::string_view text) {
    const auto first = text.find_first_not_of(' ');
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

char32_t parseHex(std::string_view text) {
    std::uint32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
    if (error != std::errc{} || end != text.data() + text.size() || value >= codePointLimit) {
        throw std::runtime_error(std::format("not a code point: '{}'", text));
    }
    return value;
}

std::uint8_t valueNamed(std::string_view name) {
    const auto found = std::ranges::find(unicode::unicodeTestValuesNames, name);
    if (found == unicode::unicodeTestValuesNames.end()) {
        throw std::runtime_error(std::format("no value named '{}'", name));
    }
    return static_cast<std::uint8_t>(found - unicode::unicodeTestValuesNames.begin());
}

// One "first..last ; Name" line, applied over what earlier lines set.
void applyLine(std::string_view line, std::vector<std::uint8_t>& values) {
    const auto semicolon = line.find(';');
    if (semicolon == std::string_view::npos) {
        throw std::runtime_error(std::format("no ';' in '{}'", line));
    }
    const std::string_view codePoints = trimmed(line.substr(0, semicolon));
    const auto dots = codePoints.find("..");
    const char32_t first = parseHex(codePoints.substr(0, dots));
    const char32_t last = dots == std::string_view::npos ? first : parseHex(codePoints.substr(dots + 2));
    const std::uint8_t value = valueNamed(trimmed(line.substr(semicolon + 1)));
    std::fill(values.begin() + first, values.begin() + last + 1, value);
}

// The file's value for every code point, read in file order: the UCD's @missing lines come before its data lines,
// and each line overrides the ones above it (UAX #44 §4.2.10).
std::vector<std::uint8_t> expectedValues(std::string_view text) {
    std::vector<std::uint8_t> values(codePointLimit, 0);
    while (!text.empty()) {
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (line.starts_with(missingPrefix)) {
            applyLine(line.substr(missingPrefix.size()), values);
            continue;
        }
        line = trimmed(line.substr(0, line.find('#')));
        if (!line.empty()) {
            applyLine(line, values);
        }
    }
    return values;
}

} // namespace

TEST(codePointTrieEveryCodePoint) {
    const std::vector<std::uint8_t> expected =
        expectedValues(test::readSourceFile("tests/data/unicode_test_values.txt"));
    int wrong = 0;
    char32_t firstWrong = 0;
    for (char32_t codePoint = 0; codePoint < codePointLimit; ++codePoint) {
        if (unicode::unicodeTestValuesTrie.get(codePoint) != expected[codePoint]) {
            firstWrong = wrong == 0 ? codePoint : firstWrong;
            ++wrong;
        }
    }
    CHECK_EQUAL(wrong, 0);
    CHECK_EQUAL(firstWrong, char32_t{0});
}

// A number from a page may be anything: past U+10FFFF it reads U+10FFFF's value, never outside the arrays.
TEST(codePointTriePastTheLastCodePoint) {
    const std::uint8_t last = unicode::unicodeTestValuesTrie.get(0x10FFFF);
    CHECK_EQUAL(last, static_cast<std::uint8_t>(unicode::UnicodeTestValues::Last));
    CHECK_EQUAL(unicode::unicodeTestValuesTrie.get(0x110000), last);
    CHECK_EQUAL(unicode::unicodeTestValuesTrie.get(0xFFFFFFFF), last);
}

// The enum and the names follow the file: its first @missing value is 0, the rest in the order first named.
TEST(codePointTrieValueNames) {
    CHECK_EQUAL(static_cast<int>(unicode::UnicodeTestValues::Other), 0);
    CHECK_EQUAL(unicode::unicodeTestValuesNames[1], std::string_view("Wide"));
    CHECK_EQUAL(unicode::unicodeTestValuesNames.size(), 8u);
}

// Every offset the lookup can follow stays inside its array, which is what makes get() safe without checks.
TEST(codePointTrieOffsetsInBounds) {
    const unicode::CodePointTrie& trie = unicode::unicodeTestValuesTrie;
    constexpr std::size_t blockSize = std::size_t{1} << unicode::CodePointTrie::blockShift;
    constexpr std::size_t chunkSize = unicode::CodePointTrie::chunkMask + 1;
    REQUIRE(trie.data.size() >= unicode::CodePointTrie::asciiLimit);
    REQUIRE(trie.index.size() >= unicode::CodePointTrie::bmpLimit >> unicode::CodePointTrie::blockShift);
    CHECK_EQUAL(trie.chunks.size(),
                (trie.highStart - unicode::CodePointTrie::bmpLimit) >> unicode::CodePointTrie::chunkShift);
    CHECK(trie.highStart <= codePointLimit);
    CHECK(std::ranges::all_of(trie.index, [&](std::uint16_t block) { return block + blockSize <= trie.data.size(); }));
    CHECK(
        std::ranges::all_of(trie.chunks, [&](std::uint16_t chunk) { return chunk + chunkSize <= trie.index.size(); }));
}
