#include "context_builder.h"
#include "context_fonts.h"
#include "file_names.h"
#include "font_builder.h"
#include "gsub_font.h"
#include "test.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "platform/system_fonts.h"
#include "text/context_subtable.h"
#include "text/font.h"
#include "text/glyph_digest.h"
#include "text/layout_table.h"
#include "text/substitution_lookup.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <vector>

// Contextual lookups' digests (HarfBuzz's collect_coverage for types 5 and 6): a subtable's is its first input
// Coverage's alone, never its backtrack's or lookahead's, as a match starts at the input's first glyph; a lookup's
// joins its subtables', and a run holding none of them skips the lookup whole.

namespace {

using test::Glyphs;
using test::letterA;
using test::letterB;
using test::letterC;
using test::letterD;

constexpr bool chained = true;
constexpr bool context = false;

text::ContextSubtable read(const std::vector<std::uint8_t>& bytes, bool isChained) {
    auto subtable = text::ContextSubtable::read(base::ByteView(bytes), isChained);
    REQUIRE(subtable.has_value());
    return *subtable;
}

// The glyphs of 0 to 9 the digest may have; glyphs under 64 are told apart exactly.
Glyphs digested(const text::GlyphDigest& digest) {
    Glyphs glyphs;
    for (std::uint16_t glyph = 0; glyph < 10; ++glyph) {
        if (digest.mayHave(glyph)) {
            glyphs.push_back(glyph);
        }
    }
    return glyphs;
}

} // namespace

// Format 1's digest is its Coverage's, not the glyphs its rules hold before, within or after the input
// (#chained-sequence-context-format-1).
TEST(contextDigestFormat1) {
    const auto bytes = test::contextFormat1(
        chained, test::coverageFormat1({1, 2}),
        {std::vector<test::ContextRuleFields>{{.backtrack = {4}, .laterInput = {3}, .lookahead = {5}}}, std::nullopt});
    CHECK(digested(read(bytes, chained).coveredGlyphs()) == (Glyphs{1, 2}));
}

// Format 2's is its Coverage's, not every glyph its ClassDefs class (#chained-sequence-context-format-2).
TEST(contextDigestFormat2) {
    const auto bytes = test::contextFormat2({
        .chained = true,
        .coverage = test::coverageFormat1({1, 3}),
        .backtrackClassDef = test::classDefFormat1(4, {1}),
        .inputClassDef = test::classDefFormat1(1, {1, 1, 1, 1, 1, 1}),
        .lookaheadClassDef = test::classDefFormat1(5, {1}),
        .sets = {std::nullopt, std::vector<test::ContextRuleFields>{{.backtrack = {1}, .lookahead = {1}}}},
    });
    CHECK(digested(read(bytes, chained).coveredGlyphs()) == (Glyphs{1, 3}));
}

// Format 3's is its first input Coverage's: chained, not the backtrack's before it nor the later input's or the
// lookahead's after it (#chained-sequence-context-format-3); a context one's, its first Coverage's.
TEST(contextDigestFormat3) {
    const auto chainedBytes = test::contextFormat3({
        .chained = true,
        .backtrack = {test::coverageFormat1({4}), test::coverageFormat1({8})},
        .input = {test::coverageFormat1({1, 2}), test::coverageFormat1({3})},
        .lookahead = {test::coverageFormat1({5}), test::coverageFormat1({6, 7})},
    });
    CHECK(digested(read(chainedBytes, chained).coveredGlyphs()) == (Glyphs{1, 2}));
    const auto contextBytes = test::contextFormat3({
        .chained = false,
        .input = {test::coverageFormat1({2}), test::coverageFormat1({3})},
    });
    CHECK(digested(read(contextBytes, context).coveredGlyphs()) == (Glyphs{2}));
}

// A lookup's digest joins its subtables': A from a format 1 subtable, B from a format 3 one whose backtrack is C and
// lookahead D. It may start at A or B, never C or D; it may apply in a run holding A or B, not in one of C and D or an
// empty one, which skip it whole.
TEST(contextDigestOfALookup) {
    const auto format1 = test::contextFormat1(chained, test::coverageFormat1({letterA}),
                                              {std::vector<test::ContextRuleFields>{{.lookahead = {letterD}}}});
    const auto format3 = test::contextFormat3({
        .chained = true,
        .backtrack = {test::coverageFormat1({letterC})},
        .input = {test::coverageFormat1({letterB})},
        .lookahead = {test::coverageFormat1({letterD})},
    });
    const test::OpenedFont font =
        test::contextFont({{.type = test::gsubType::chainedContext, .subtables = {format1, format3}}}, {0});
    const text::SubstitutionLookup lookup = test::lookupOf(font, 0);
    CHECK(lookup.mayStartAt(letterA));
    CHECK(lookup.mayStartAt(letterB));
    CHECK(!lookup.mayStartAt(letterC));
    CHECK(!lookup.mayStartAt(letterD));
    CHECK(lookup.mayApplyIn(test::digestOf({letterC, letterA})));
    CHECK(lookup.mayApplyIn(test::digestOf({letterB})));
    CHECK(!lookup.mayApplyIn(test::digestOf({letterC, letterD})));
    CHECK(!lookup.mayApplyIn(test::digestOf({})));
}

namespace {

constexpr std::uint16_t contextType = 5;
constexpr std::uint16_t chainedContextType = 6;

// Where a contextual subtable holds its first input Coverage's offset, read from the font's bytes, not by our reader:
// formats 1 and 2 at 2; a context format 3's first of its Coverages at 6; a chained format 3's past its backtrack
// Coverages, at 4 + 2 * backtrackGlyphCount + 2 (#sequence-context-format-1 to #chained-sequence-context-format-3).
std::optional<std::uint64_t> firstInputCoverageAt(base::ByteView subtable, bool isChained) {
    if (subtable.size() < 4) {
        return std::nullopt;
    }
    const std::uint16_t format = subtable.u16(0);
    if (format == 1 || format == 2) {
        return 2;
    }
    if (format != 3) {
        return std::nullopt;
    }
    return isChained ? 4 + 2 * std::uint64_t(subtable.u16(2)) + 2 : 6;
}

// The first glyph a contextual lookup's subtables cover that its digest says it may not start at, "" when none.
std::string falseNoIn(const text::Lookup& lookup, std::uint16_t numGlyphs, std::size_t& checked) {
    const auto read = text::SubstitutionLookup::read(lookup, numGlyphs);
    if (!read) {
        return "";
    }
    const bool isChained = lookup.type == chainedContextType;
    for (const base::ByteView& subtable : lookup.subtables) {
        const auto at = firstInputCoverageAt(subtable, isChained);
        const auto coverage = at ? text::coverageAt(subtable, *at) : std::unexpected(text::FontError::BadLookup);
        if (!coverage) {
            continue;
        }
        ++checked;
        for (std::uint16_t glyph = 0; glyph < numGlyphs; ++glyph) {
            if (coverage->indexOf(glyph) && !read->mayStartAt(glyph)) {
                return std::format("glyph {}", glyph);
            }
        }
    }
    return "";
}

} // namespace

// Every contextual lookup of every system face's GSUB, Latin's or not: each glyph a subtable's first input Coverage
// covers is one the lookup may start at.
TEST(contextDigestNeverSaysNoInSystemFaces) {
    std::size_t checked = 0;
    std::vector<std::string> wrong;
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        const auto file = platform::MappedFile::open(face.path);
        REQUIRE(file.has_value());
        const auto font = text::openFont(base::ByteView(file->bytes()), face.faceIndex);
        REQUIRE(font.has_value());
        const auto table = text::readGsub(*font);
        if (!table) {
            continue;
        }
        for (std::uint16_t index = 0; index < table->lookupCount(); ++index) {
            const auto lookup = table->lookup(index);
            if (!lookup || (lookup->type != contextType && lookup->type != chainedContextType)) {
                continue;
            }
            const std::string falseNo = falseNoIn(*lookup, font->maxp.numGlyphs, checked);
            if (!falseNo.empty()) {
                wrong.push_back(std::format("{} face {} lookup {}: {}", test::lowercaseFileName(face.path),
                                            face.faceIndex, index, falseNo));
            }
        }
    }
    CHECK(checked > 10000);
    CHECK_EQUAL(wrong.size(), 0u);
    for (std::size_t index = 0; index < wrong.size() && index < 10; ++index) {
        CHECK_EQUAL(wrong[index], "");
    }
}
