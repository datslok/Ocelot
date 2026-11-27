#include "text/substitution_lookup.h"

#include <ranges>
#include <stdexcept>
#include <utility>

namespace text {

namespace {

// substFormat, coverageOffset, then deltaGlyphID (single format 1), glyphCount (single format 2) or sequenceCount
// (multiple format 1).
constexpr std::uint64_t headerSize = 6;
// A Sequence's glyphCount.
constexpr std::uint64_t sequenceHeaderSize = 2;

// Every glyph id of the count at the offset inside the table and among the font's glyphs.
bool glyphsInside(base::ByteView table, std::uint64_t at, std::uint16_t count, std::uint16_t numGlyphs) {
    const auto glyphs = table.slice(at, 2 * std::uint64_t(count));
    if (!glyphs) {
        return false;
    }
    for (std::uint16_t index = 0; index < count; ++index) {
        if (glyphs->u16(2 * std::size_t(index)) >= numGlyphs) {
            return false;
        }
    }
    return true;
}

// Format 2's substitutes (#single-substitution-format-2): "glyphCount ... must be the same as the number of glyph IDs
// in the Coverage table", refused when not, as kerning refuses a PairSet count off its Coverage (HarfBuzz lets the
// glyphs past the array match nothing).
bool singleFormat2Fits(base::ByteView subtable, std::uint32_t covered, std::uint16_t numGlyphs) {
    const std::uint16_t glyphCount = subtable.u16(4);
    return glyphCount == covered && glyphsInside(subtable, headerSize, glyphCount, numGlyphs);
}

// Format 1's Sequences (#multiple-substitution-format-1): one a covered glyph, "ordered by Coverage index", each
// inside the subtable with its glyphs.
bool sequencesFit(base::ByteView subtable, std::uint32_t covered, std::uint16_t numGlyphs) {
    const std::uint16_t sequenceCount = subtable.u16(4);
    if (sequenceCount != covered || !subtable.slice(headerSize, 2 * std::uint64_t(sequenceCount))) {
        return false;
    }
    for (std::uint16_t index = 0; index < sequenceCount; ++index) {
        const auto sequence = subtableTableAt(subtable, headerSize + 2 * std::uint64_t(index));
        if (!sequence || sequence->size() < sequenceHeaderSize) {
            return false;
        }
        if (!glyphsInside(*sequence, sequenceHeaderSize, sequence->u16(0), numGlyphs)) {
            return false;
        }
    }
    return true;
}

} // namespace

SubstitutionSubtable::SubstitutionSubtable(base::ByteView table, Coverage coverage, std::uint16_t lookupType,
                                           std::uint16_t format, std::uint16_t numGlyphs)
    : table(table), coverage(coverage), lookupType(lookupType), format(format), numGlyphs(numGlyphs) {
    coverage.addTo(covered);
}

std::expected<SubstitutionSubtable, FontError>
SubstitutionSubtable::read(base::ByteView subtable, std::uint16_t lookupType, std::uint16_t numGlyphs) {
    if (lookupType != substitutionType::single && lookupType != substitutionType::multiple) {
        throw std::invalid_argument("a substitution subtable of a lookup type not read");
    }
    const auto header = subtable.slice(0, headerSize);
    if (!header) {
        return std::unexpected(FontError::BadLookup);
    }
    const std::uint16_t format = header->u16(0);
    const bool known = format == 1 || (lookupType == substitutionType::single && format == 2);
    if (!known) {
        return std::unexpected(FontError::BadLookup);
    }
    const auto coverage = coverageAt(subtable, 2);
    if (!coverage) {
        return std::unexpected(coverage.error());
    }
    if (lookupType == substitutionType::single && format == 2 &&
        !singleFormat2Fits(subtable, coverage->size(), numGlyphs)) {
        return std::unexpected(FontError::BadLookup);
    }
    if (lookupType == substitutionType::multiple && !sequencesFit(subtable, coverage->size(), numGlyphs)) {
        return std::unexpected(FontError::BadLookup);
    }
    return SubstitutionSubtable(subtable, *coverage, lookupType, format, numGlyphs);
}

// Single format 1 adds deltaGlyphID "modulo 65536" (#single-substitution-format-1). A sum past the font's glyphs is
// not made, so the next subtable is asked, where HarfBuzz would give that glyph: nothing after shaping then meets a
// glyph the font lacks (rule 9).
std::optional<Replacement> SubstitutionSubtable::replacementFor(std::uint16_t glyph) const {
    if (!covered.mayHave(glyph)) {
        return std::nullopt;
    }
    const std::optional<std::uint32_t> index = coverage.indexOf(glyph);
    if (!index) {
        return std::nullopt;
    }
    if (lookupType == substitutionType::single && format == 1) {
        const auto substitute = static_cast<std::uint16_t>((glyph + table.i16(4)) & 0xFFFF);
        return substitute < numGlyphs ? std::optional(Replacement(substitute)) : std::nullopt;
    }
    if (lookupType == substitutionType::single) {
        return Replacement(table.u16(headerSize + 2 * std::size_t(*index)));
    }
    const base::ByteView sequence = *subtableTableAt(table, headerSize + 2 * std::uint64_t(*index));
    const std::uint16_t count = sequence.u16(0);
    return Replacement(*sequence.slice(sequenceHeaderSize, 2 * std::uint64_t(count)), count);
}

namespace {

// Each of the lookup's subtables read by read(bytes); the first broken one's error refuses them all.
template <typename Subtable>
std::expected<std::vector<Subtable>, FontError> readEach(const Lookup& lookup, auto read) {
    std::vector<Subtable> subtables;
    subtables.reserve(lookup.subtables.size());
    for (const base::ByteView& bytes : lookup.subtables) {
        auto subtable = read(bytes);
        if (!subtable) {
            return std::unexpected(subtable.error());
        }
        subtables.push_back(std::move(*subtable));
    }
    return subtables;
}

} // namespace

SubstitutionLookup::SubstitutionLookup(const Lookup& lookup)
    : lookupFlag(lookup.flag), filteringSet(lookup.markFilteringSet) {}

std::expected<SubstitutionLookup, FontError> SubstitutionLookup::read(const Lookup& lookup, std::uint16_t numGlyphs) {
    if (!isReadSubstitutionType(lookup.type)) {
        throw std::invalid_argument("a substitution lookup of a type not read");
    }
    SubstitutionLookup result(lookup);
    if (lookup.type == substitutionType::ligature) {
        auto ligatures = readEach<LigatureSubtable>(
            lookup, [&](base::ByteView bytes) { return LigatureSubtable::read(bytes, numGlyphs); });
        if (!ligatures) {
            return std::unexpected(ligatures.error());
        }
        result.lookupKind = SubstitutionKind::Ligature;
        result.ligatures = std::move(*ligatures);
        result.seconds = GlyphDigest();
        for (const LigatureSubtable& subtable : result.ligatures) {
            result.covered.unite(subtable.coveredGlyphs());
            result.seconds.unite(subtable.secondGlyphs());
        }
        return result;
    }
    if (lookup.type == substitutionType::context || lookup.type == substitutionType::chainedContext) {
        const bool chained = lookup.type == substitutionType::chainedContext;
        auto contexts = readEach<ContextSubtable>(
            lookup, [&](base::ByteView bytes) { return ContextSubtable::read(bytes, chained); });
        if (!contexts) {
            return std::unexpected(contexts.error());
        }
        result.lookupKind = SubstitutionKind::Contextual;
        result.changesLength = true;
        result.contexts = std::move(*contexts);
        for (const ContextSubtable& subtable : result.contexts) {
            result.covered.unite(subtable.coveredGlyphs());
        }
        return result;
    }
    auto subtables = readEach<SubstitutionSubtable>(
        lookup, [&](base::ByteView bytes) { return SubstitutionSubtable::read(bytes, lookup.type, numGlyphs); });
    if (!subtables) {
        return std::unexpected(subtables.error());
    }
    result.subtables = std::move(*subtables);
    result.changesLength = lookup.type == substitutionType::multiple;
    for (const SubstitutionSubtable& subtable : result.subtables) {
        result.covered.unite(subtable.coveredGlyphs());
    }
    return result;
}

void SubstitutionLookup::appendLookupIndices(std::vector<std::uint16_t>& indices) const {
    for (const ContextSubtable& subtable : contexts) {
        subtable.appendLookupIndices(indices);
    }
}

std::optional<Replacement> SubstitutionLookup::replacementFor(std::uint16_t glyph) const {
    for (const SubstitutionSubtable& subtable : subtables) {
        if (auto found = subtable.replacementFor(glyph)) {
            return found;
        }
    }
    return std::nullopt;
}

} // namespace text
