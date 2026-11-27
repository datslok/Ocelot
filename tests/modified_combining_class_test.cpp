#include "font_builder.h"
#include "harfbuzz_shaper.h"
#include "test.h"

#include "text/modified_combining_class.h"
#include "unicode/canonical_combining_class.h"
#include "unicode/general_category.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <vector>

// HarfBuzz's modified combining classes, which it keeps to itself, read from what it does with them: it sorts the
// marks after a letter by them (_hb_ot_shape_normalize's reordering), so after A, of two marks it puts first the one
// of the smaller class, keeping their order when the classes are equal. Every pair of classes is checked.

namespace {

constexpr char32_t letterA = U'A';
// The marks hb_unicode_funcs_t::modified_combining_class moves by code point, each checked as a class of its own.
constexpr std::array<char32_t, 3> movedMarks = {0x1A60, 0x0FC6, 0x0F39};
// Candidates kept for each class: the first that HarfBuzz leaves as it is after A becomes its representative.
constexpr std::size_t candidatesPerClass = 3;

bool isMark(char32_t codePoint) {
    const unicode::GeneralCategory category = unicode::generalCategory(codePoint);
    return category == unicode::GeneralCategory::Mn || category == unicode::GeneralCategory::Mc ||
           category == unicode::GeneralCategory::Me;
}

// The first few marks of each nonzero class, and the moved marks under keys past any class.
std::map<int, std::vector<char32_t>> candidateMarks() {
    std::map<int, std::vector<char32_t>> candidates;
    for (std::size_t index = 0; index < movedMarks.size(); ++index) {
        candidates[256 + static_cast<int>(index)].push_back(movedMarks[index]);
    }
    for (char32_t codePoint = 0; codePoint < 0x110000; ++codePoint) {
        const std::uint8_t canonical = unicode::canonicalCombiningClass(codePoint);
        const bool moved = std::ranges::contains(movedMarks, codePoint);
        if (canonical == 0 || moved || !isMark(codePoint) || candidates[canonical].size() == candidatesPerClass) {
            continue;
        }
        candidates[canonical].push_back(codePoint);
    }
    std::erase_if(candidates, [](const auto& entry) { return entry.second.empty(); });
    return candidates;
}

std::u16string utf16(std::initializer_list<char32_t> codePoints) {
    std::u16string text;
    for (char32_t codePoint : codePoints) {
        if (codePoint < 0x10000) {
            text.push_back(static_cast<char16_t>(codePoint));
            continue;
        }
        text.push_back(static_cast<char16_t>(0xD800 + ((codePoint - 0x10000) >> 10)));
        text.push_back(static_cast<char16_t>(0xDC00 + ((codePoint - 0x10000) & 0x3FF)));
    }
    return text;
}

// A font of glyph 1 for A and a glyph for each mark, numbered in order from 2.
std::vector<std::uint8_t> markFont(const std::vector<char32_t>& marks) {
    std::vector<test::Format12Group> groups = {{.startCharCode = letterA, .endCharCode = letterA, .startGlyphID = 1}};
    std::vector<char32_t> sorted = marks;
    std::ranges::sort(sorted);
    for (char32_t mark : sorted) {
        const auto glyph = static_cast<std::uint32_t>(2 + (std::ranges::find(marks, mark) - marks.begin()));
        groups.push_back({.startCharCode = mark, .endCharCode = mark, .startGlyphID = glyph});
    }
    auto tables = test::fontWithGlyphs(std::vector<std::vector<std::uint8_t>>(marks.size() + 2));
    tables = test::withTable(
        tables, test::cmapTable({{.platformID = 3, .encodingID = 10, .subtable = test::format12Subtable(groups)}}));
    return test::fontFile(tables);
}

} // namespace

TEST(modifiedCombiningClassOrdersMarksAsHarfBuzz) {
    std::vector<char32_t> marks;
    for (const auto& [key, candidates] : candidateMarks()) {
        marks.insert(marks.end(), candidates.begin(), candidates.end());
    }
    const std::vector<std::uint8_t> font = markFont(marks);
    const auto glyphOf = [&](char32_t mark) {
        return static_cast<std::uint16_t>(2 + (std::ranges::find(marks, mark) - marks.begin()));
    };
    // A representative a class: a mark HarfBuzz neither decomposes nor composes after A.
    std::vector<char32_t> representatives;
    for (const auto& [key, candidates] : candidateMarks()) {
        for (char32_t mark : candidates) {
            const auto glyphs = test::shapeWithHarfBuzz(font, 0, utf16({letterA, mark}));
            if (glyphs.size() == 2 && glyphs[1].glyph == glyphOf(mark)) {
                representatives.push_back(mark);
                break;
            }
        }
    }
    CHECK(representatives.size() > 50);
    std::size_t mismatches = 0;
    std::string first;
    for (char32_t left : representatives) {
        for (char32_t right : representatives) {
            if (left == right) {
                continue;
            }
            const auto glyphs = test::shapeWithHarfBuzz(font, 0, utf16({letterA, left, right}));
            REQUIRE(glyphs.size() == 3);
            const bool swapped = glyphs[1].glyph == glyphOf(right);
            const bool ourSwap = text::modifiedCombiningClass(left) > text::modifiedCombiningClass(right);
            if (swapped != ourSwap) {
                first = first.empty() ? std::format("U+{:04X} then U+{:04X}", std::uint32_t(left), std::uint32_t(right))
                                      : first;
                ++mismatches;
            }
        }
    }
    CHECK_EQUAL(mismatches, 0u);
    CHECK_EQUAL(first, "");
}

// Every character of a class but 0 is a mark (General_Category M), so modifiedCombiningClass gives non-marks 0, as
// HarfBuzz, without asking: a Unicode version that broke this would fail here.
TEST(combiningClassesOnlyMarks) {
    char32_t firstNotMark = 0;
    for (char32_t codePoint = 0; codePoint < 0x110000 && firstNotMark == 0; ++codePoint) {
        if (unicode::canonicalCombiningClass(codePoint) != 0 && !isMark(codePoint)) {
            firstNotMark = codePoint;
        }
    }
    CHECK_EQUAL(firstNotMark, char32_t{0});
}

// Letters are class 0; a mark keeps its class where HarfBuzz does not move it, and takes HarfBuzz's where it does.
TEST(modifiedCombiningClassOfMarksAlone) {
    CHECK_EQUAL(text::modifiedCombiningClass(U'A'), 0);
    CHECK_EQUAL(text::modifiedCombiningClass(0x0301), 230);
    CHECK_EQUAL(text::modifiedCombiningClass(0x05B0), 22);
    CHECK_EQUAL(text::modifiedCombiningClass(0x0F39), 127);
}
