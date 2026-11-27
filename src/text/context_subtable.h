#pragma once

#include "base/byte_view.h"
#include "text/class_def.h"
#include "text/coverage.h"
#include "text/font_error.h"
#include "text/glyph_digest.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

namespace text {

// A SequenceLookupRecord (https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2#sequence-lookup-record):
// the lookup to apply at a position of the matched input. Either may be past what it names, a record that then does
// nothing, as in HarfBuzz (apply_lookup skips a position past the input; recurse finds no lookup past the list).
struct SequenceLookupRecord {
    std::uint16_t sequenceIndex = 0;
    std::uint16_t lookupIndex = 0;
};

// One of a rule's three sequences, each position matched by a glyph id (format 1), a class in a ClassDef (format 2)
// or a Coverage (format 3). Views bytes and Coverages its subtable holds, which must outlive it.
class RuleSequence {
public:
    // A sequence of no positions.
    RuleSequence() = default;

    static RuleSequence ofGlyphs(base::ByteView values, std::uint16_t count);
    static RuleSequence ofClasses(base::ByteView values, std::uint16_t count, const ClassDef& classes);
    static RuleSequence ofCoverages(std::span<const Coverage> coverages);

    std::uint16_t size() const {
        return count;
    }

    // Whether the glyph matches the position; an index past size() is the caller's bug and throws.
    bool matches(std::uint16_t index, std::uint16_t glyph) const;

private:
    enum class Kind : std::uint8_t { Glyphs, Classes, Coverages };

    base::ByteView values;
    ClassDef classes;
    std::span<const Coverage> coverages;
    std::uint16_t count = 0;
    Kind kind = Kind::Glyphs;
};

// A rule (#sequence-context-format-1 to 3, #chained-sequence-context-format-1 to 3): backtrack in reverse logical
// order, nearest glyph first, as the spec stores it; the input past its first glyph, which the subtable's Coverage (or
// format 3's first one) has already matched; lookahead in logical order; then its records, applied in their order.
// A context rule (type 5) has no backtrack or lookahead.
class ContextRule {
public:
    ContextRule(RuleSequence backtrack, RuleSequence laterInput, RuleSequence lookahead, base::ByteView records)
        : backtrackGlyphs(backtrack), laterInputGlyphs(laterInput), lookaheadGlyphs(lookahead), records(records) {}

    const RuleSequence& backtrack() const {
        return backtrackGlyphs;
    }

    // The input's positions after its first: position i here is the input's i + 1.
    const RuleSequence& laterInput() const {
        return laterInputGlyphs;
    }

    const RuleSequence& lookahead() const {
        return lookaheadGlyphs;
    }

    // The input's length, its first glyph included.
    std::uint16_t inputCount() const {
        return static_cast<std::uint16_t>(laterInputGlyphs.size() + 1);
    }

    std::uint16_t recordCount() const {
        return static_cast<std::uint16_t>(records.size() / 4);
    }

    SequenceLookupRecord record(std::uint16_t index) const;

private:
    RuleSequence backtrackGlyphs;
    RuleSequence laterInputGlyphs;
    RuleSequence lookaheadGlyphs;
    base::ByteView records;
};

class ContextSubtable;

// The rules to try at a glyph, "ordered by preference": the first that matches wins.
class ContextRuleSet {
public:
    // A null rule set's: no rules.
    ContextRuleSet() = default;
    ContextRuleSet(const ContextSubtable& subtable, base::ByteView table) : subtable(&subtable), table(table) {}

    std::uint16_t size() const;
    ContextRule rule(std::uint16_t index) const;

private:
    const ContextSubtable* subtable = nullptr;
    // Format 1 and 2's rule set; format 3 has its one rule and no rule set.
    base::ByteView table;
};

// A contextual (GSUB type 5) or chained contextual (type 6) substitution subtable, any of the three formats each;
// GPOS types 7 and 8 share them. Checked whole when read: every rule set and rule inside, every Coverage and ClassDef
// read. Views the font file's bytes, which must outlive it; a rule set or rule views it too.
class ContextSubtable {
public:
    // The subtable from its start to the end of its table, as LayoutTable::lookup gives it; chained for type 6.
    static std::expected<ContextSubtable, FontError> read(base::ByteView subtable, bool chained);

    // The rules to try when the glyph is the input's first; nothing when the subtable does not cover it. Format 2
    // picks the set by the glyph's input class, none past the sets; the digest answers first, as in the others.
    std::optional<ContextRuleSet> rulesFor(std::uint16_t glyph) const;

    // The glyphs that may start a match: its Coverage's digest, format 3's first input Coverage's.
    const GlyphDigest& coveredGlyphs() const {
        return covered;
    }

    // Every record's lookup index, each rule's in order, appended: the lookups it may apply.
    void appendLookupIndices(std::vector<std::uint16_t>& indices) const;

private:
    friend class ContextRuleSet;

    ContextSubtable(base::ByteView table, bool chained, std::uint16_t format);

    static std::expected<ContextSubtable, FontError> readFormat3(base::ByteView subtable, bool chained);
    std::expected<void, FontError> readClassDefs();

    // The rule at an offset in a rule set, which read() checked.
    ContextRule ruleAt(base::ByteView ruleSet, std::uint16_t index) const;
    ContextRule format3Rule() const;
    // The rule set at the index, or none for a null offset or an index past the sets.
    ContextRuleSet ruleSet(std::uint32_t index) const;
    std::uint16_t ruleSetCount() const;

    base::ByteView table;
    // Format 1 and 2's; format 3's first input Coverage is coverages[backtrackCount].
    Coverage coverage;
    // Format 2's; a context subtable's one ClassDef is all three.
    ClassDef backtrackClasses;
    ClassDef inputClasses;
    ClassDef lookaheadClasses;
    // Format 3's, backtrack then input then lookahead, and its one rule's records.
    std::vector<Coverage> coverages;
    base::ByteView format3Records;
    GlyphDigest covered;
    std::uint16_t format = 0;
    std::uint16_t backtrackCount = 0;
    std::uint16_t inputCount = 0;
    bool chained = false;
};

} // namespace text
