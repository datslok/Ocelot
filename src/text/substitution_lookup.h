#pragma once

#include "base/byte_view.h"
#include "text/context_subtable.h"
#include "text/coverage.h"
#include "text/font_error.h"
#include "text/glyph_digest.h"
#include "text/layout_table.h"
#include "text/ligature_subtable.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

namespace text {

// The GSUB lookup types read so far (https://learn.microsoft.com/en-us/typography/opentype/spec/gsub
// #table-organization); alternate (3) and reverse chaining (8) are not, as Latin's features use neither.
namespace substitutionType {
constexpr std::uint16_t single = 1;
constexpr std::uint16_t multiple = 2;
constexpr std::uint16_t ligature = 4;
constexpr std::uint16_t context = 5;
constexpr std::uint16_t chainedContext = 6;
} // namespace substitutionType

// Whether the type is one SubstitutionLookup reads.
constexpr bool isReadSubstitutionType(std::uint16_t type) {
    return type == substitutionType::single || type == substitutionType::multiple ||
           type == substitutionType::ligature || type == substitutionType::context ||
           type == substitutionType::chainedContext;
}

// How a lookup's pass runs: one glyph replaced by its Replacement (single, multiple), ligatures made, or contexts
// matched (types 5 and 6, which apply other lookups).
enum class SubstitutionKind : std::uint8_t { Replacing, Ligature, Contextual };

// The glyphs a subtable puts in one glyph's place, in order: none (the glyph deleted), one or more.
class Replacement {
public:
    explicit Replacement(std::uint16_t glyph) : single(glyph), count(1) {}

    // A Sequence's substitute glyph ids, count of them, already checked inside its bytes.
    Replacement(base::ByteView glyphIds, std::uint16_t count) : glyphIds(glyphIds), count(count), listed(true) {}

    std::uint16_t size() const {
        return count;
    }

    std::uint16_t glyph(std::uint16_t index) const {
        return listed ? glyphIds.u16(2 * std::size_t(index)) : single;
    }

private:
    base::ByteView glyphIds;
    std::uint16_t single = 0;
    std::uint16_t count = 0;
    bool listed = false;
};

// One subtable of a single substitution lookup (#lookup-type-1-subtable-single-substitution, formats 1 and 2) or a
// multiple one (#lookup-type-2-subtable-multiple-substitution, format 1). Checked whole when read, every glyph it can
// put in a glyph's place among the font's but format 1's, whose sums are checked as made; so answering a glyph is a
// binary search that cannot go wrong. Views the font file's bytes, which must outlive it.
class SubstitutionSubtable {
public:
    // The subtable from its start to the end of its table, as LayoutTable::lookup gives it, of the lookup type given;
    // a type but single or multiple is the caller's bug and throws. numGlyphs is maxp's.
    static std::expected<SubstitutionSubtable, FontError> read(base::ByteView subtable, std::uint16_t lookupType,
                                                               std::uint16_t numGlyphs);

    // What the subtable puts in the glyph's place; nothing when it does not cover it, and the next subtable is asked.
    // The digest answers first, as HarfBuzz's hb_applicable_t::apply, so most uncovered glyphs cost no search.
    std::optional<Replacement> replacementFor(std::uint16_t glyph) const;

    // The glyphs it may cover: its Coverage's digest.
    const GlyphDigest& coveredGlyphs() const {
        return covered;
    }

private:
    SubstitutionSubtable(base::ByteView table, Coverage coverage, std::uint16_t lookupType, std::uint16_t format,
                         std::uint16_t numGlyphs);

    base::ByteView table;
    Coverage coverage;
    GlyphDigest covered;
    std::uint16_t lookupType = 0;
    std::uint16_t format = 0;
    std::uint16_t numGlyphs = 0;
};

// A single, multiple, ligature or contextual substitution lookup: its subtables in order, the first that applies at a
// glyph deciding (GSUB #lookup-table, as HarfBuzz's apply_forward). Views the font file's bytes, which must outlive it.
class SubstitutionLookup {
public:
    // Each subtable checked; the first broken one's error refuses the whole lookup, which substitution then drops
    // alone, as kerning does (docs/research/KERNING.md). A lookup of another type is the caller's bug and throws.
    static std::expected<SubstitutionLookup, FontError> read(const Lookup& lookup, std::uint16_t numGlyphs);

    // A single or multiple substitution's replacement of the glyph; nothing in a ligature lookup.
    std::optional<Replacement> replacementFor(std::uint16_t glyph) const;

    // False when no glyph of a run whose glyphs the digest holds can start a match: none is covered, or, in a
    // ligature lookup, none can be a ligature's second component. The lookup is then skipped whole, as in HarfBuzz's
    // hb_ot_map_t::apply.
    bool mayApplyIn(const GlyphDigest& run) const {
        return covered.mayIntersect(run) && seconds.mayIntersect(run);
    }

    // False when no subtable covers the glyph, which the lookup's pass then steps past (HarfBuzz's apply_forward).
    bool mayStartAt(std::uint16_t glyph) const {
        return covered.mayHave(glyph);
    }

    // Whether its pass may change the run's length and write glyphs it has read: a multiple substitution grows the
    // run or deletes a glyph, merging clusters in place; a contextual one does through the lookups it nests, rewinding.
    // Such a pass works on a copy of the run it can be undone to.
    bool mayChangeLength() const {
        return changesLength;
    }

    // A ligature lookup's subtables are ligatureSubtables(), a contextual one's contextSubtables().
    SubstitutionKind kind() const {
        return lookupKind;
    }

    std::span<const LigatureSubtable> ligatureSubtables() const {
        return ligatures;
    }

    std::span<const ContextSubtable> contextSubtables() const {
        return contexts;
    }

    // Every lookup a contextual lookup's records name, appended (ContextSubtable::appendLookupIndices); none for the
    // other kinds.
    void appendLookupIndices(std::vector<std::uint16_t>& indices) const;

    // The lookup flag, which says what glyphs it skips (lookupFlag).
    std::uint16_t flag() const {
        return lookupFlag;
    }

    // GDEF's mark glyph set the flag's useMarkFilteringSet names; 0 when it does not.
    std::uint16_t markFilteringSet() const {
        return filteringSet;
    }

private:
    explicit SubstitutionLookup(const Lookup& lookup);

    std::uint16_t lookupFlag = 0;
    std::uint16_t filteringSet = 0;
    // Its subtables' digests joined; the ligatures' second components, every glyph in other lookups.
    GlyphDigest covered;
    GlyphDigest seconds = GlyphDigest::full();
    std::vector<SubstitutionSubtable> subtables;
    std::vector<LigatureSubtable> ligatures;
    std::vector<ContextSubtable> contexts;
    SubstitutionKind lookupKind = SubstitutionKind::Replacing;
    bool changesLength = false;
};

} // namespace text
