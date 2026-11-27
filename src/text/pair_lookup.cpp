#include "text/pair_lookup.h"

#include <bit>
#include <stdexcept>
#include <utility>

namespace text {

namespace {

// posFormat, coverageOffset, valueFormat1, valueFormat2, pairSetCount.
constexpr std::uint64_t format1HeaderSize = 10;
// posFormat, coverageOffset, valueFormat1, valueFormat2, classDef1Offset, classDef2Offset, class1Count, class2Count.
constexpr std::uint64_t format2HeaderSize = 16;
// A PairSet's pairValueCount.
constexpr std::uint64_t pairSetHeaderSize = 2;
// The ValueFormat bits the spec defines: four values, then four device offsets; the rest are "reserved for future
// use (set to zero)".
constexpr std::uint16_t definedValueBits = 0x00FF;
// coverageIndexOf's answer for a glyph not covered, and the value its cache keeps for one (HarfBuzz's MAX_VALUE).
constexpr std::uint32_t notCovered = 0xFFFFFFFF;
constexpr std::uint32_t notCoveredMark = 255;

// HarfBuzz's ClassDef::get_class through a cache: a class up to 255 kept, a larger one read each time.
std::uint16_t classThrough(const ClassDef& classDef, std::uint16_t glyph, MappingCache* cache) {
    std::uint32_t kept = 0;
    if (cache != nullptr && cache->get(glyph, kept)) {
        return static_cast<std::uint16_t>(kept);
    }
    const std::uint16_t glyphClass = classDef.classOf(glyph);
    if (cache != nullptr) {
        cache->set(glyph, glyphClass);
    }
    return glyphClass;
}

// "The length of a value record is determined by the number of bits set in the ValueFormat"; 2 bytes a field.
std::uint64_t valueSize(std::uint16_t valueFormat) {
    return 2 * std::uint64_t(std::popcount(valueFormat));
}

// The value record at the offset, its fields read in the spec's order: XPlacement, YPlacement, XAdvance, YAdvance.
// Device offsets after them are skipped.
ValueRecord valueAt(base::ByteView table, std::uint64_t at, std::uint16_t valueFormat) {
    std::int32_t fields[4] = {};
    for (std::uint16_t bit = 0; bit < 4; ++bit) {
        if ((valueFormat & (1u << bit)) != 0) {
            fields[bit] = table.i16(at);
            at += 2;
        }
    }
    return {.xPlacement = fields[0], .yPlacement = fields[1], .xAdvance = fields[2], .yAdvance = fields[3]};
}

std::expected<ClassDef, FontError> classDefAt(base::ByteView subtable, std::uint64_t offsetAt) {
    const auto table = subtableTableAt(subtable, offsetAt);
    if (!table) {
        return std::unexpected(table.error());
    }
    return ClassDef::read(*table);
}

// Format 1's PairSets (#pair-adjustment-positioning-format-1-adjustments-for-glyph-pairs): one for each covered
// glyph, "ordered by Coverage Index"; each its records inside, "ordered by secondGlyph", checked strictly increasing
// so the binary search finds a second glyph and finds it once. HarfBuzz lets a covered glyph without a PairSet match
// nothing; checked whole once, we refuse the lookup instead.
bool pairSetsInside(base::ByteView table, std::uint32_t coveredCount, std::uint64_t recordSize) {
    if (table.u16(8) != coveredCount || !table.slice(0, format1HeaderSize + 2 * std::uint64_t{coveredCount})) {
        return false;
    }
    for (std::uint32_t index = 0; index < coveredCount; ++index) {
        const auto pairSet = table.sliceFrom(table.u16(format1HeaderSize + 2 * std::uint64_t{index}));
        if (!pairSet || pairSet->size() < pairSetHeaderSize) {
            return false;
        }
        const std::uint16_t pairCount = pairSet->u16(0);
        if (!pairSet->slice(0, pairSetHeaderSize + recordSize * pairCount)) {
            return false;
        }
        for (std::uint32_t pair = 1; pair < pairCount; ++pair) {
            const std::uint64_t at = pairSetHeaderSize + recordSize * pair;
            if (pairSet->u16(at) <= pairSet->u16(at - recordSize)) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

PairSubtable::PairSubtable(base::ByteView table, Coverage coverage) : table(table), coverage(coverage) {
    coverage.addTo(covered);
}

std::expected<PairSubtable, FontError> PairSubtable::read(base::ByteView subtable) {
    if (subtable.size() < 2) {
        return std::unexpected(FontError::BadLookup);
    }
    const std::uint16_t format = subtable.u16(0);
    if (format != 1 && format != 2) {
        return std::unexpected(FontError::BadLookup);
    }
    const auto header = subtable.slice(0, format == 1 ? format1HeaderSize : format2HeaderSize);
    if (!header) {
        return std::unexpected(FontError::BadLookup);
    }
    const std::uint16_t valueFormat1 = header->u16(4);
    const std::uint16_t valueFormat2 = header->u16(6);
    if (((valueFormat1 | valueFormat2) & ~definedValueBits) != 0) {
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
    PairSubtable result(subtable, *coverage);
    result.format = format;
    result.valueFormat1 = valueFormat1;
    result.valueFormat2 = valueFormat2;
    const std::uint64_t recordSize = valueSize(valueFormat1) + valueSize(valueFormat2);
    if (format == 1) {
        if (!pairSetsInside(subtable, coverage->size(), 2 + recordSize)) {
            return std::unexpected(FontError::BadLookup);
        }
        return result;
    }
    // Format 2 (#pair-adjustment-positioning-format-2-class-pair-adjustment): both ClassDefs, then the
    // class1Count by class2Count matrix inside.
    const auto classDef1 = classDefAt(subtable, 8);
    const auto classDef2 = classDefAt(subtable, 10);
    if (!classDef1 || !classDef2) {
        return std::unexpected(classDef1 ? classDef2.error() : classDef1.error());
    }
    result.classDef1 = *classDef1;
    result.classDef2 = *classDef2;
    result.class1Count = header->u16(12);
    result.class2Count = header->u16(14);
    if (!subtable.slice(0, format2HeaderSize + recordSize * result.class1Count * result.class2Count)) {
        return std::unexpected(FontError::BadLookup);
    }
    return result;
}

std::optional<PairAdjustment> PairSubtable::adjustment(std::uint16_t left, std::uint16_t right,
                                                       MappingCache* caches) const {
    if (!covered.mayHave(left)) {
        return std::nullopt;
    }
    const std::uint32_t coverageIndex = coverageIndexOf(left, caches);
    if (coverageIndex == notCovered) {
        return std::nullopt;
    }
    return format == 1 ? format1Adjustment(coverageIndex, right) : format2Adjustment(left, right, caches);
}

// HarfBuzz's Coverage::get_coverage through a cache: an index up to 254 kept, 255 for a glyph not covered; a larger
// index is searched for each time. notCovered, not an optional: see DirectMappedCache::get.
std::uint32_t PairSubtable::coverageIndexOf(std::uint16_t glyph, MappingCache* cache) const {
    std::uint32_t kept = 0;
    if (cache != nullptr && cache->get(glyph, kept)) {
        return kept < notCoveredMark ? kept : notCovered;
    }
    const auto index = coverage.indexOf(glyph);
    if (cache != nullptr) {
        if (!index) {
            cache->set(glyph, notCoveredMark);
        } else if (*index < notCoveredMark) {
            cache->set(glyph, *index);
        }
    }
    return index ? *index : notCovered;
}

// The left glyph's PairSet, by its Coverage Index; a binary search there for the right glyph.
std::optional<PairAdjustment> PairSubtable::format1Adjustment(std::uint32_t coverageIndex, std::uint16_t right) const {
    const std::uint64_t recordSize = 2 + valueSize(valueFormat1) + valueSize(valueFormat2);
    const std::uint64_t pairSetAt = table.u16(format1HeaderSize + 2 * std::uint64_t{coverageIndex});
    std::uint32_t low = 0;
    std::uint32_t high = table.u16(pairSetAt);
    while (low < high) {
        const std::uint32_t middle = low + (high - low) / 2;
        const std::uint64_t at = pairSetAt + pairSetHeaderSize + recordSize * middle;
        const std::uint16_t secondGlyph = table.u16(at);
        if (secondGlyph == right) {
            return adjustmentAt(at + 2);
        }
        if (secondGlyph < right) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return std::nullopt;
}

// The matrix cell of the two glyphs' classes. A class past the matrix matches nothing, as HarfBuzz reads it
// (PairPosFormat2 apply, "klass1 >= class1Count"), so the next subtable is asked; not refused when read, as finding
// one would mean reading every class the ClassDefs hold.
std::optional<PairAdjustment> PairSubtable::format2Adjustment(std::uint16_t left, std::uint16_t right,
                                                              MappingCache* caches) const {
    const std::uint16_t class1 = classThrough(classDef1, left, caches == nullptr ? nullptr : caches + 1);
    const std::uint16_t class2 = classThrough(classDef2, right, caches == nullptr ? nullptr : caches + 2);
    if (class1 >= class1Count || class2 >= class2Count) {
        return std::nullopt;
    }
    const std::uint64_t recordSize = valueSize(valueFormat1) + valueSize(valueFormat2);
    return adjustmentAt(format2HeaderSize + recordSize * (std::uint64_t{class1} * class2Count + class2));
}

// value1 at the offset, value2 right after it.
PairAdjustment PairSubtable::adjustmentAt(std::uint64_t at) const {
    return {
        .first = valueAt(table, at, valueFormat1),
        .second = valueAt(table, at + valueSize(valueFormat1), valueFormat2),
        .positionsSecond = valueFormat2 != 0,
    };
}

PairLookup::PairLookup(const Lookup& lookup, std::vector<PairSubtable> subtables)
    : lookupFlag(lookup.flag), filteringSet(lookup.markFilteringSet), subtables(std::move(subtables)) {
    std::size_t cacheCount = 0;
    for (std::size_t index = 0; index < this->subtables.size(); ++index) {
        covered.unite(this->subtables[index].coveredGlyphs());
        if (index < cachedSubtables) {
            cacheCount += this->subtables[index].cacheCount();
        }
    }
    caches.resize(cacheCount);
}

std::expected<PairLookup, FontError> PairLookup::read(const Lookup& lookup) {
    // GPOS's lookup type 2, Pair Adjustment Positioning.
    if (lookup.type != 2) {
        throw std::invalid_argument("a pair lookup read from a lookup of another type");
    }
    std::vector<PairSubtable> subtables;
    subtables.reserve(lookup.subtables.size());
    for (const base::ByteView& bytes : lookup.subtables) {
        auto subtable = PairSubtable::read(bytes);
        if (!subtable) {
            return std::unexpected(subtable.error());
        }
        subtables.push_back(std::move(*subtable));
    }
    return PairLookup(lookup, std::move(subtables));
}

std::optional<PairAdjustment> PairLookup::adjustment(std::uint16_t left, std::uint16_t right) const {
    std::size_t cacheAt = 0;
    for (std::size_t index = 0; index < subtables.size(); ++index) {
        const PairSubtable& subtable = subtables[index];
        MappingCache* subtableCaches = index < cachedSubtables ? caches.data() + cacheAt : nullptr;
        if (auto found = subtable.adjustment(left, right, subtableCaches)) {
            return found;
        }
        if (index < cachedSubtables) {
            cacheAt += subtable.cacheCount();
        }
    }
    return std::nullopt;
}

} // namespace text
