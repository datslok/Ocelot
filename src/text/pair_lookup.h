#pragma once

#include "base/byte_view.h"
#include "text/class_def.h"
#include "text/coverage.h"
#include "text/font_error.h"
#include "text/glyph_digest.h"
#include "text/layout_table.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

namespace text {

// A ValueRecord's numbers (https://learn.microsoft.com/en-us/typography/opentype/spec/gpos#value-record), in font
// units; a field its value format leaves out is 0. Device tables are not read (docs/research/KERNING.md). 32-bit, so
// the values of several lookups add without overflowing.
struct ValueRecord {
    std::int32_t xPlacement = 0;
    std::int32_t yPlacement = 0;
    std::int32_t xAdvance = 0;
    std::int32_t yAdvance = 0;

    bool operator==(const ValueRecord&) const = default;

    ValueRecord& operator+=(const ValueRecord& other) {
        xPlacement += other.xPlacement;
        yPlacement += other.yPlacement;
        xAdvance += other.xAdvance;
        yAdvance += other.yAdvance;
        return *this;
    }
};

// What a pair subtable does to a pair: the first glyph's value and the second's.
struct PairAdjustment {
    ValueRecord first;
    ValueRecord second;
    // The subtable's valueFormat2 names fields: the second glyph is positioned too, so the next pair starts after it,
    // as HarfBuzz does (PairPosFormat1 and 2's apply, "if (len2)").
    bool positionsSecond = false;

    bool operator==(const PairAdjustment&) const = default;
};

// One subtable of a pair adjustment lookup (https://learn.microsoft.com/en-us/typography/opentype/spec/gpos
// #lookup-type-2-subtable-pair-adjustment-positioning), format 1 (pairs of glyphs) or 2 (pairs of classes). Checked
// whole when read, so answering a pair is binary searches that cannot go wrong. Views the font file's bytes, which
// must outlive it.
class PairSubtable {
public:
    // The subtable from its start to the end of its table, as LayoutTable::lookup gives it.
    static std::expected<PairSubtable, FontError> read(base::ByteView subtable);

    // What the subtable does to the pair; nothing when it does not match it, and the next subtable is asked. The
    // digest answers first, as HarfBuzz's hb_applicable_t::apply, so most left glyphs it does not cover cost no search.
    std::optional<PairAdjustment> adjustment(std::uint16_t left, std::uint16_t right) const;

    // The left glyphs it may cover: its Coverage's digest.
    const GlyphDigest& coveredGlyphs() const {
        return covered;
    }

private:
    PairSubtable(base::ByteView table, Coverage coverage);

    std::optional<PairAdjustment> format1Adjustment(std::uint32_t coverageIndex, std::uint16_t right) const;
    std::optional<PairAdjustment> format2Adjustment(std::uint16_t left, std::uint16_t right) const;
    PairAdjustment adjustmentAt(std::uint64_t at) const;

    base::ByteView table;
    Coverage coverage;
    GlyphDigest covered;
    std::uint16_t format = 0;
    std::uint16_t valueFormat1 = 0;
    std::uint16_t valueFormat2 = 0;
    // Format 2's ClassDefs and matrix size; unused by format 1.
    ClassDef classDef1;
    ClassDef classDef2;
    std::uint16_t class1Count = 0;
    std::uint16_t class2Count = 0;
};

// A pair adjustment lookup: its subtables in order, the first that matches a pair deciding (GPOS #lookup-table, "the
// first subtable that applies"). Views the font file's bytes, which must outlive it.
class PairLookup {
public:
    // Each subtable checked; the first broken one's error refuses the whole lookup, which kerning then drops alone
    // (docs/research/KERNING.md). A lookup of a type but 2 is the caller's bug and throws.
    static std::expected<PairLookup, FontError> read(const Lookup& lookup);

    // What the lookup does to the pair, the glyphs side by side; nothing when no subtable matches it.
    std::optional<PairAdjustment> adjustment(std::uint16_t left, std::uint16_t right) const;

    // False when no glyph of a run whose glyphs the digest holds can start a pair: no subtable covers any. The lookup
    // is then skipped whole, as in HarfBuzz's hb_ot_map_t::apply.
    bool mayApplyIn(const GlyphDigest& run) const {
        return covered.mayIntersect(run);
    }

    // False when no subtable covers the glyph, which then starts no pair (HarfBuzz's apply_forward).
    bool mayStartAt(std::uint16_t glyph) const {
        return covered.mayHave(glyph);
    }

    // The lookup flag, which says what glyphs kerning skips (lookupFlag).
    std::uint16_t flag() const {
        return lookupFlag;
    }

    // GDEF's mark glyph set the flag's useMarkFilteringSet names; 0 when it does not.
    std::uint16_t markFilteringSet() const {
        return filteringSet;
    }

private:
    PairLookup(const Lookup& lookup, std::vector<PairSubtable> subtables);

    std::uint16_t lookupFlag = 0;
    std::uint16_t filteringSet = 0;
    // Its subtables' digests joined.
    GlyphDigest covered;
    std::vector<PairSubtable> subtables;
};

} // namespace text
