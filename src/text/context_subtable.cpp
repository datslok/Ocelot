#include "text/context_subtable.h"

#include "text/layout_table.h"

#include <stdexcept>

namespace text {

namespace {

// A SequenceLookupRecord's sequenceIndex and lookupListIndex.
constexpr std::uint64_t recordSize = 4;
// A rule set's ruleCount.
constexpr std::uint64_t ruleSetHeaderSize = 2;

// Counted arrays one after the other, as rules and format 3 headers store them, read from a position on; a read past
// the table fails it and every read after.
class ArrayCursor {
public:
    explicit ArrayCursor(base::ByteView table, std::uint64_t at = 0) : table(table), at(at) {}

    std::uint16_t count() {
        const auto field = ok ? table.slice(at, 2) : std::nullopt;
        ok = field.has_value();
        at += 2;
        return ok ? field->u16(0) : 0;
    }

    // An input's count, which includes its first glyph, so 0 names no input and fails in every format: HarfBuzz's
    // format 3 sanitize refuses it too, its formats 1 and 2 read it as one glyph; no font on Windows 11 has either.
    std::uint16_t inputCount() {
        const std::uint16_t value = count();
        ok = ok && value > 0;
        return ok ? value : 1;
    }

    // The input's count less its first glyph, which the Coverage matches.
    std::uint16_t laterInputCount() {
        return static_cast<std::uint16_t>(inputCount() - 1);
    }

    // count items of itemSize bytes; where they start is offsetOf().
    base::ByteView items(std::uint16_t itemCount, std::uint64_t itemSize) {
        const auto values = ok ? table.slice(at, itemCount * itemSize) : std::nullopt;
        ok = values.has_value();
        start = at;
        at += itemCount * itemSize;
        return ok ? *values : base::ByteView();
    }

    // Where the last items() started in the table.
    std::uint64_t offsetOf() const {
        return start;
    }

    bool fits() const {
        return ok;
    }

private:
    base::ByteView table;
    std::uint64_t at = 0;
    std::uint64_t start = 0;
    bool ok = true;
};

// A rule's arrays: values of 16 bits each but records.
struct RuleParts {
    base::ByteView backtrack;
    std::uint16_t backtrackCount = 0;
    base::ByteView laterInput;
    std::uint16_t laterInputCount = 0;
    base::ByteView lookahead;
    std::uint16_t lookaheadCount = 0;
    base::ByteView records;
};

// A SequenceRule or ClassSequenceRule (#sequence-context-format-1, -2): glyphCount, seqLookupCount, the input past
// its first glyph, the records; a ChainedSequenceRule or ChainedClassSequenceRule (#chained-sequence-context-format-1,
// -2): each array after its count, backtrack, input, lookahead, records. Nothing when it does not fit its table.
std::optional<RuleParts> ruleParts(base::ByteView rule, bool chained) {
    ArrayCursor cursor(rule);
    RuleParts parts;
    if (!chained) {
        parts.laterInputCount = cursor.laterInputCount();
        const std::uint16_t recordCount = cursor.count();
        parts.laterInput = cursor.items(parts.laterInputCount, 2);
        parts.records = cursor.items(recordCount, recordSize);
        return cursor.fits() ? std::optional(parts) : std::nullopt;
    }
    parts.backtrackCount = cursor.count();
    parts.backtrack = cursor.items(parts.backtrackCount, 2);
    parts.laterInputCount = cursor.laterInputCount();
    parts.laterInput = cursor.items(parts.laterInputCount, 2);
    parts.lookaheadCount = cursor.count();
    parts.lookahead = cursor.items(parts.lookaheadCount, 2);
    parts.records = cursor.items(cursor.count(), recordSize);
    return cursor.fits() ? std::optional(parts) : std::nullopt;
}

// Where format 1 and 2 keep their rule set count, the offsets right after it: format 1's after its Coverage, format
// 2's after its ClassDef, or a chained one's three.
std::uint64_t ruleSetCountAt(std::uint16_t format, bool chained) {
    if (format == 1) {
        return 4;
    }
    return chained ? 10 : 6;
}

// The rule set at the subtable's offset and every rule inside; a null offset holds no rules, as the spec allows
// ("offsets may be NULL"; DejaVu Sans' class 0 sets are). A rule's offset the spec gives no null, so one is refused.
bool ruleSetFits(base::ByteView subtable, std::uint64_t offsetAt, bool chained) {
    if (subtable.u16(offsetAt) == 0) {
        return true;
    }
    const auto set = subtableTableAt(subtable, offsetAt);
    if (!set || set->size() < ruleSetHeaderSize) {
        return false;
    }
    const std::uint16_t ruleCount = set->u16(0);
    if (!set->slice(ruleSetHeaderSize, 2 * std::uint64_t(ruleCount))) {
        return false;
    }
    for (std::uint16_t index = 0; index < ruleCount; ++index) {
        const auto rule = subtableTableAt(*set, ruleSetHeaderSize + 2 * std::uint64_t(index));
        if (!rule || !ruleParts(*rule, chained)) {
            return false;
        }
    }
    return true;
}

} // namespace

RuleSequence RuleSequence::ofGlyphs(base::ByteView values, std::uint16_t count) {
    RuleSequence sequence;
    sequence.values = values;
    sequence.count = count;
    sequence.kind = Kind::Glyphs;
    return sequence;
}

RuleSequence RuleSequence::ofClasses(base::ByteView values, std::uint16_t count, const ClassDef& classes) {
    RuleSequence sequence = ofGlyphs(values, count);
    sequence.classes = classes;
    sequence.kind = Kind::Classes;
    return sequence;
}

RuleSequence RuleSequence::ofCoverages(std::span<const Coverage> coverages) {
    RuleSequence sequence;
    sequence.coverages = coverages;
    sequence.count = static_cast<std::uint16_t>(coverages.size());
    sequence.kind = Kind::Coverages;
    return sequence;
}

bool RuleSequence::matches(std::uint16_t index, std::uint16_t glyph) const {
    if (index >= count) {
        throw std::out_of_range("a rule sequence position past its end");
    }
    switch (kind) {
    case Kind::Glyphs:
        return values.u16(2 * std::size_t(index)) == glyph;
    case Kind::Classes:
        return values.u16(2 * std::size_t(index)) == classes.classOf(glyph);
    case Kind::Coverages:
        return coverages[index].indexOf(glyph).has_value();
    }
    return false;
}

SequenceLookupRecord ContextRule::record(std::uint16_t index) const {
    const std::size_t at = recordSize * index;
    return {.sequenceIndex = records.u16(at), .lookupIndex = records.u16(at + 2)};
}

std::uint16_t ContextRuleSet::size() const {
    if (subtable == nullptr) {
        return 0;
    }
    return subtable->format == 3 ? 1 : table.u16(0);
}

ContextRule ContextRuleSet::rule(std::uint16_t index) const {
    if (index >= size()) {
        throw std::out_of_range("a rule past its rule set");
    }
    return subtable->format == 3 ? subtable->format3Rule() : subtable->ruleAt(table, index);
}

ContextSubtable::ContextSubtable(base::ByteView table, bool chained, std::uint16_t format)
    : table(table), format(format), chained(chained) {}

// Format 1 and 2 (#sequence-context-format-1, -2, #chained-sequence-context-format-1, -2): a Coverage, format 2's
// ClassDefs, the rule sets. Format 1's "seqRuleSetCount" counts sets "ordered by Coverage index", refused when it is
// not the Coverage's, as the other subtables' counts are; format 2's sets are by class, as many as the font has.
// Format 3 (#sequence-context-format-3, #chained-sequence-context-format-3): a Coverage each position, the records.
std::expected<ContextSubtable, FontError> ContextSubtable::read(base::ByteView subtable, bool chained) {
    if (subtable.size() < 2) {
        return std::unexpected(FontError::BadLookup);
    }
    const std::uint16_t format = subtable.u16(0);
    if (format == 3) {
        return readFormat3(subtable, chained);
    }
    if (format != 1 && format != 2) {
        return std::unexpected(FontError::BadLookup);
    }
    const std::uint64_t countAt = ruleSetCountAt(format, chained);
    if (!subtable.slice(0, countAt + 2)) {
        return std::unexpected(FontError::BadLookup);
    }
    ContextSubtable result(subtable, chained, format);
    const auto coverage = coverageAt(subtable, 2);
    if (!coverage) {
        return std::unexpected(coverage.error());
    }
    result.coverage = *coverage;
    if (format == 2) {
        const auto classes = result.readClassDefs();
        if (!classes) {
            return std::unexpected(classes.error());
        }
    }
    const std::uint16_t setCount = subtable.u16(countAt);
    const bool countFits = format == 2 || setCount == coverage->size();
    if (!countFits || !subtable.slice(countAt + 2, 2 * std::uint64_t(setCount))) {
        return std::unexpected(FontError::BadLookup);
    }
    for (std::uint16_t index = 0; index < setCount; ++index) {
        if (!ruleSetFits(subtable, countAt + 2 + 2 * std::uint64_t(index), chained)) {
            return std::unexpected(FontError::BadLookup);
        }
    }
    result.coverage.addTo(result.covered);
    return result;
}

// Format 2's ClassDefs: a context subtable's one at 4 serves all three; a chained one's backtrack, input and lookahead
// at 4, 6 and 8.
std::expected<void, FontError> ContextSubtable::readClassDefs() {
    const std::uint64_t inputAt = chained ? 6 : 4;
    const auto input = classDefAt(table, inputAt);
    if (!input) {
        return std::unexpected(input.error());
    }
    inputClasses = *input;
    backtrackClasses = *input;
    lookaheadClasses = *input;
    if (!chained) {
        return {};
    }
    const auto backtrack = classDefAt(table, 4);
    if (!backtrack) {
        return std::unexpected(backtrack.error());
    }
    const auto lookahead = classDefAt(table, 8);
    if (!lookahead) {
        return std::unexpected(lookahead.error());
    }
    backtrackClasses = *backtrack;
    lookaheadClasses = *lookahead;
    return {};
}

// A context subtable's glyphCount, seqLookupCount, then the Coverage offsets and records; a chained one's backtrack,
// input and lookahead offsets after their counts, then the records. Every Coverage read; an input of none refused.
std::expected<ContextSubtable, FontError> ContextSubtable::readFormat3(base::ByteView subtable, bool chained) {
    ContextSubtable result(subtable, chained, 3);
    ArrayCursor cursor(subtable, 2);
    std::vector<std::uint64_t> offsetsAt;
    const auto addOffsets = [&](std::uint16_t count) {
        cursor.items(count, 2);
        for (std::uint16_t index = 0; index < count && cursor.fits(); ++index) {
            offsetsAt.push_back(cursor.offsetOf() + 2 * std::uint64_t(index));
        }
    };
    if (!chained) {
        result.inputCount = cursor.inputCount();
        const std::uint16_t recordCount = cursor.count();
        addOffsets(result.inputCount);
        result.format3Records = cursor.items(recordCount, recordSize);
    } else {
        result.backtrackCount = cursor.count();
        addOffsets(result.backtrackCount);
        result.inputCount = cursor.inputCount();
        addOffsets(result.inputCount);
        addOffsets(cursor.count());
        result.format3Records = cursor.items(cursor.count(), recordSize);
    }
    if (!cursor.fits()) {
        return std::unexpected(FontError::BadLookup);
    }
    for (std::uint64_t offsetAt : offsetsAt) {
        const auto coverage = coverageAt(subtable, offsetAt);
        if (!coverage) {
            return std::unexpected(coverage.error());
        }
        result.coverages.push_back(*coverage);
    }
    result.coverages[result.backtrackCount].addTo(result.covered);
    return result;
}

std::uint16_t ContextSubtable::ruleSetCount() const {
    return table.u16(ruleSetCountAt(format, chained));
}

ContextRuleSet ContextSubtable::ruleSet(std::uint32_t index) const {
    if (index >= ruleSetCount()) {
        return {};
    }
    const std::uint64_t offsetAt = ruleSetCountAt(format, chained) + 2 + 2 * std::uint64_t(index);
    if (table.u16(offsetAt) == 0) {
        return {};
    }
    return ContextRuleSet(*this, *subtableTableAt(table, offsetAt));
}

ContextRule ContextSubtable::ruleAt(base::ByteView set, std::uint16_t index) const {
    const base::ByteView rule = *subtableTableAt(set, ruleSetHeaderSize + 2 * std::uint64_t(index));
    const RuleParts parts = *ruleParts(rule, chained);
    if (format == 1) {
        return ContextRule(RuleSequence::ofGlyphs(parts.backtrack, parts.backtrackCount),
                           RuleSequence::ofGlyphs(parts.laterInput, parts.laterInputCount),
                           RuleSequence::ofGlyphs(parts.lookahead, parts.lookaheadCount), parts.records);
    }
    return ContextRule(RuleSequence::ofClasses(parts.backtrack, parts.backtrackCount, backtrackClasses),
                       RuleSequence::ofClasses(parts.laterInput, parts.laterInputCount, inputClasses),
                       RuleSequence::ofClasses(parts.lookahead, parts.lookaheadCount, lookaheadClasses), parts.records);
}

ContextRule ContextSubtable::format3Rule() const {
    const std::span<const Coverage> all = coverages;
    const std::size_t laterInputAt = std::size_t(backtrackCount) + 1;
    const std::size_t lookaheadAt = std::size_t(backtrackCount) + inputCount;
    return ContextRule(RuleSequence::ofCoverages(all.first(backtrackCount)),
                       RuleSequence::ofCoverages(all.subspan(laterInputAt, inputCount - 1)),
                       RuleSequence::ofCoverages(all.subspan(lookaheadAt)), format3Records);
}

std::optional<ContextRuleSet> ContextSubtable::rulesFor(std::uint16_t glyph) const {
    if (!covered.mayHave(glyph)) {
        return std::nullopt;
    }
    if (format == 3) {
        return coverages[backtrackCount].indexOf(glyph) ? std::optional(ContextRuleSet(*this, {})) : std::nullopt;
    }
    const std::optional<std::uint32_t> index = coverage.indexOf(glyph);
    if (!index) {
        return std::nullopt;
    }
    return ruleSet(format == 1 ? *index : inputClasses.classOf(glyph));
}

void ContextSubtable::appendLookupIndices(std::vector<std::uint16_t>& indices) const {
    const auto appendRules = [&](const ContextRuleSet& set) {
        for (std::uint16_t index = 0; index < set.size(); ++index) {
            const ContextRule rule = set.rule(index);
            for (std::uint16_t record = 0; record < rule.recordCount(); ++record) {
                indices.push_back(rule.record(record).lookupIndex);
            }
        }
    };
    if (format == 3) {
        appendRules(ContextRuleSet(*this, {}));
        return;
    }
    for (std::uint16_t index = 0; index < ruleSetCount(); ++index) {
        appendRules(ruleSet(index));
    }
}

} // namespace text
