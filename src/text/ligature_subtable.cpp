#include "text/ligature_subtable.h"

#include "text/layout_table.h"

namespace text {

namespace {

// substFormat, coverageOffset, ligatureSetCount.
constexpr std::uint64_t headerSize = 6;
// A LigatureSet's ligatureCount; a Ligature's ligatureGlyph and componentCount.
constexpr std::uint64_t setHeaderSize = 2;
constexpr std::uint64_t ligatureHeaderSize = 4;

// The Ligature at the set's offset, its components inside the table and its glyph among the font's.
bool ligatureFits(base::ByteView set, std::uint64_t offsetAt, std::uint16_t numGlyphs) {
    const auto ligature = subtableTableAt(set, offsetAt);
    if (!ligature || ligature->size() < ligatureHeaderSize || ligature->u16(0) >= numGlyphs) {
        return false;
    }
    const std::uint16_t componentCount = ligature->u16(2);
    const std::uint64_t laterComponents = componentCount == 0 ? 0 : componentCount - 1;
    return ligature->slice(ligatureHeaderSize, 2 * laterComponents).has_value();
}

// The LigatureSet at the subtable's offset (#ligature-substitution-format-1): its offsets and every Ligature inside.
bool setFits(base::ByteView subtable, std::uint64_t offsetAt, std::uint16_t numGlyphs) {
    const auto set = subtableTableAt(subtable, offsetAt);
    if (!set || set->size() < setHeaderSize) {
        return false;
    }
    const std::uint16_t ligatureCount = set->u16(0);
    if (!set->slice(setHeaderSize, 2 * std::uint64_t(ligatureCount))) {
        return false;
    }
    for (std::uint16_t index = 0; index < ligatureCount; ++index) {
        if (!ligatureFits(*set, setHeaderSize + 2 * std::uint64_t(index), numGlyphs)) {
            return false;
        }
    }
    return true;
}

} // namespace

Ligature LigatureSet::ligature(std::uint16_t index) const {
    const base::ByteView ligature = *subtableTableAt(table, setHeaderSize + 2 * std::uint64_t(index));
    const std::uint16_t componentCount = ligature.u16(2);
    const std::uint64_t laterComponents = componentCount == 0 ? 0 : componentCount - 1;
    return Ligature(ligature.u16(0), *ligature.slice(ligatureHeaderSize, 2 * laterComponents), componentCount);
}

// "ligatureSetCount: Number of LigatureSet tables", one a covered glyph "ordered by Coverage index": refused when the
// counts differ, as the other subtables' are.
std::expected<LigatureSubtable, FontError> LigatureSubtable::read(base::ByteView subtable, std::uint16_t numGlyphs) {
    const auto header = subtable.slice(0, headerSize);
    if (!header || header->u16(0) != 1) {
        return std::unexpected(FontError::BadLookup);
    }
    const auto coverageTable = subtableTableAt(subtable, 2);
    if (!coverageTable) {
        return std::unexpected(coverageTable.error());
    }
    const auto coverage = Coverage::read(*coverageTable);
    if (!coverage) {
        return std::unexpected(coverage.error());
    }
    const std::uint16_t setCount = header->u16(4);
    if (setCount != coverage->size() || !subtable.slice(headerSize, 2 * std::uint64_t(setCount))) {
        return std::unexpected(FontError::BadLookup);
    }
    for (std::uint16_t index = 0; index < setCount; ++index) {
        if (!setFits(subtable, headerSize + 2 * std::uint64_t(index), numGlyphs)) {
            return std::unexpected(FontError::BadLookup);
        }
    }
    return LigatureSubtable(subtable, *coverage);
}

// Read from the sets, which read() has checked.
LigatureSubtable::LigatureSubtable(base::ByteView table, Coverage coverage) : table(table), coverage(coverage) {
    coverage.addTo(covered);
    for (std::uint32_t index = 0; index < coverage.size(); ++index) {
        const LigatureSet set(*subtableTableAt(table, headerSize + 2 * std::uint64_t(index)));
        for (std::uint16_t entry = 0; entry < set.size(); ++entry) {
            const Ligature ligature = set.ligature(entry);
            if (ligature.componentCount() < 2) {
                seconds = GlyphDigest::full();
                return;
            }
            seconds.add(ligature.component(1));
        }
    }
}

std::optional<LigatureSet> LigatureSubtable::setFor(std::uint16_t glyph) const {
    if (!covered.mayHave(glyph)) {
        return std::nullopt;
    }
    const std::optional<std::uint32_t> index = coverage.indexOf(glyph);
    if (!index) {
        return std::nullopt;
    }
    return LigatureSet(*subtableTableAt(table, headerSize + 2 * std::uint64_t(*index)));
}

} // namespace text
