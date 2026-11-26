#include "text/layout_table.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

namespace text {

namespace {

// majorVersion, minorVersion, scriptListOffset, featureListOffset, lookupListOffset; version 1.1's
// featureVariationsOffset after them is not read.
constexpr std::uint64_t headerSize = 10;
constexpr std::uint16_t majorVersion = 1;
// A ScriptRecord or FeatureRecord: a tag and an Offset16.
constexpr std::uint64_t recordSize = 6;
// lookupOrderOffset, requiredFeatureIndex, featureIndexCount.
constexpr std::uint64_t langSysHeaderSize = 6;
// featureParamsOffset, lookupIndexCount.
constexpr std::uint64_t featureHeaderSize = 4;
// lookupType, lookupFlag, subTableCount.
constexpr std::uint64_t lookupHeaderSize = 6;
// posFormat or substFormat, extensionLookupType, extensionOffset (Offset32).
constexpr std::uint64_t extensionSize = 8;

std::uint16_t countOf(base::ByteView list) {
    return list.size() == 0 ? 0 : list.u16(0);
}

// The list at the header's offset, its count and entries checked inside the table; the view runs to the table's end,
// as the list's own offsets reach past its entries. A null offset is an empty list, as HarfBuzz reads it: the spec
// gives these lists no null, but an empty view needs no special case later.
std::optional<base::ByteView> listAt(base::ByteView table, std::uint16_t offset, std::uint64_t entrySize) {
    if (offset == 0) {
        return base::ByteView();
    }
    const auto list = table.sliceFrom(offset);
    if (!list || list->size() < 2 || !list->slice(0, 2 + entrySize * list->u16(0))) {
        return std::nullopt;
    }
    return list;
}

// The table at an Offset16 from the start of its parent, with room for its fixed header and count-sized array: the
// header's last u16 is the count, each entry 2 bytes.
std::optional<base::ByteView> arrayTableAt(base::ByteView parent, std::uint16_t offset, std::uint64_t fixedSize) {
    const auto table = parent.sliceFrom(offset);
    if (!table || table->size() < fixedSize) {
        return std::nullopt;
    }
    if (!table->slice(0, fixedSize + 2 * std::uint64_t{table->u16(fixedSize - 2)})) {
        return std::nullopt;
    }
    return table;
}

// The script's default language system (#script-table, #language-system-table), after its Script table; nothing when
// it has none. Other language systems are not read yet, so not checked.
std::optional<base::ByteView> defaultLangSys(base::ByteView script) {
    const std::uint16_t defaultLangSysOffset = script.u16(0);
    if (defaultLangSysOffset == 0) {
        return std::nullopt;
    }
    return arrayTableAt(script, defaultLangSysOffset, langSysHeaderSize);
}

// Each script's Script table holds its header, and its default language system its feature indices, each naming a
// feature of the FeatureList.
bool scriptsInside(base::ByteView scriptList, std::uint16_t featureCount) {
    for (std::uint32_t index = 0; index < countOf(scriptList); ++index) {
        const auto script = scriptList.sliceFrom(scriptList.u16(2 + recordSize * index + 4));
        if (!script || script->size() < 4) {
            return false;
        }
        if (script->u16(0) == 0) {
            continue;
        }
        const auto langSys = defaultLangSys(*script);
        if (!langSys) {
            return false;
        }
        for (std::uint32_t feature = 0; feature < langSys->u16(4); ++feature) {
            if (langSys->u16(langSysHeaderSize + 2 * feature) >= featureCount) {
                return false;
            }
        }
    }
    return true;
}

// Each Feature table holds its lookup indices, each naming a lookup of the LookupList.
bool featuresInside(base::ByteView featureList, std::uint16_t lookupCount) {
    for (std::uint32_t index = 0; index < countOf(featureList); ++index) {
        const auto feature = arrayTableAt(featureList, featureList.u16(2 + recordSize * index + 4), featureHeaderSize);
        if (!feature) {
            return false;
        }
        for (std::uint32_t lookup = 0; lookup < feature->u16(2); ++lookup) {
            if (feature->u16(featureHeaderSize + 2 * lookup) >= lookupCount) {
                return false;
            }
        }
    }
    return true;
}

struct Extended {
    std::uint16_t type = 0;
    base::ByteView subtable;
};

// An Extension subtable (GPOS #lookup-type-9, GSUB #lookup-type-7): format 1, the type of the subtable it points to,
// which "must not be" the extension type itself, and an Offset32 from its own start.
std::expected<Extended, FontError> followExtension(base::ByteView extension, std::uint16_t extensionType) {
    const auto header = extension.slice(0, extensionSize);
    if (!header || header->u16(0) != 1 || header->u16(2) == extensionType) {
        return std::unexpected(FontError::BadLookup);
    }
    const auto subtable = extension.sliceFrom(header->u32(4));
    if (!subtable) {
        return std::unexpected(FontError::BadLookup);
    }
    return Extended{.type = header->u16(2), .subtable = *subtable};
}

} // namespace

LayoutTable::LayoutTable(base::ByteView scriptList, base::ByteView featureList, base::ByteView lookupList,
                         std::uint16_t extensionType)
    : scriptList(scriptList), featureList(featureList), lookupList(lookupList), extensionType(extensionType),
      lookupTotal(countOf(lookupList)) {}

std::expected<LayoutTable, FontError> LayoutTable::read(base::ByteView table, std::uint16_t extensionType) {
    const auto header = table.slice(0, headerSize);
    if (!header || header->u16(0) != majorVersion) {
        return std::unexpected(FontError::BadLayoutTable);
    }
    const auto scripts = listAt(table, header->u16(4), recordSize);
    const auto features = listAt(table, header->u16(6), recordSize);
    const auto lookups = listAt(table, header->u16(8), 2);
    if (!scripts || !features || !lookups || !featuresInside(*features, countOf(*lookups)) ||
        !scriptsInside(*scripts, countOf(*features))) {
        return std::unexpected(FontError::BadLayoutTable);
    }
    return LayoutTable(*scripts, *features, *lookups, extensionType);
}

// The first ScriptRecord of the tag, as a linear search: the spec asks the records sorted by tag, but a few dozen at
// most need no binary search, and an unsorted list still reads. Every Script table was checked when the table was
// read.
std::optional<base::ByteView> LayoutTable::script(std::uint32_t scriptTag) const {
    for (std::uint32_t index = 0; index < countOf(scriptList); ++index) {
        const std::uint64_t at = 2 + recordSize * index;
        if (scriptList.u32(at) == scriptTag) {
            return *scriptList.sliceFrom(scriptList.u16(at + 4));
        }
    }
    return std::nullopt;
}

bool LayoutTable::hasScript(std::uint32_t scriptTag) const {
    return script(scriptTag).has_value();
}

// The Feature tables of the tag the script's default language system lists, in its order. Every language system and
// Feature table was checked when the table was read.
std::vector<base::ByteView> LayoutTable::features(std::uint32_t scriptTag, std::uint32_t featureTag) const {
    std::vector<base::ByteView> found;
    const auto scriptTable = script(scriptTag);
    const auto langSys = scriptTable ? defaultLangSys(*scriptTable) : std::nullopt;
    if (!langSys) {
        return found;
    }
    for (std::uint32_t entry = 0; entry < langSys->u16(4); ++entry) {
        const std::uint64_t featureAt = 2 + recordSize * langSys->u16(langSysHeaderSize + 2 * entry);
        if (featureList.u32(featureAt) == featureTag) {
            found.push_back(*featureList.sliceFrom(featureList.u16(featureAt + 4)));
        }
    }
    return found;
}

bool LayoutTable::hasFeature(std::uint32_t scriptTag, std::uint32_t featureTag) const {
    return !features(scriptTag, featureTag).empty();
}

std::vector<std::uint16_t> LayoutTable::lookupIndices(std::uint32_t scriptTag, std::uint32_t featureTag) const {
    std::vector<std::uint16_t> indices;
    for (const base::ByteView& feature : features(scriptTag, featureTag)) {
        for (std::uint32_t lookup = 0; lookup < feature.u16(2); ++lookup) {
            indices.push_back(feature.u16(featureHeaderSize + 2 * lookup));
        }
    }
    std::ranges::sort(indices);
    const auto repeated = std::ranges::unique(indices);
    indices.erase(repeated.begin(), repeated.end());
    return indices;
}

// The Lookup table (#lookup-table): its header, subtable offsets and, with useMarkFilteringSet, the set's index, all
// inside; each subtable inside the table; an extension's subtables all of one type ("must have the same
// extensionLookupType").
std::expected<Lookup, FontError> LayoutTable::lookup(std::uint16_t index) const {
    if (index >= lookupTotal) {
        throw std::out_of_range("a lookup index past the LookupList");
    }
    const auto table = lookupList.sliceFrom(lookupList.u16(2 + 2 * std::uint64_t{index}));
    if (!table || table->size() < lookupHeaderSize) {
        return std::unexpected(FontError::BadLookup);
    }
    const std::uint16_t flag = table->u16(2);
    const std::uint16_t subTableCount = table->u16(4);
    const bool hasMarkFilteringSet = (flag & lookupFlag::useMarkFilteringSet) != 0;
    const std::uint64_t markFilteringSetAt = lookupHeaderSize + 2 * std::uint64_t{subTableCount};
    if (!table->slice(0, markFilteringSetAt + (hasMarkFilteringSet ? 2 : 0))) {
        return std::unexpected(FontError::BadLookup);
    }
    Lookup result{
        .type = table->u16(0),
        .flag = flag,
        .markFilteringSet = hasMarkFilteringSet ? table->u16(markFilteringSetAt) : std::uint16_t{0},
        .subtables = {},
    };
    result.subtables.reserve(subTableCount);
    const bool isExtension = result.type == extensionType;
    std::optional<std::uint16_t> extendedType;
    for (std::uint32_t subtableIndex = 0; subtableIndex < subTableCount; ++subtableIndex) {
        const auto subtable = table->sliceFrom(table->u16(lookupHeaderSize + 2 * subtableIndex));
        if (!subtable) {
            return std::unexpected(FontError::BadLookup);
        }
        if (!isExtension) {
            result.subtables.push_back(*subtable);
            continue;
        }
        const auto extended = followExtension(*subtable, extensionType);
        if (!extended || (extendedType && *extendedType != extended->type)) {
            return std::unexpected(FontError::BadLookup);
        }
        extendedType = extended->type;
        result.subtables.push_back(extended->subtable);
    }
    if (extendedType) {
        result.type = *extendedType;
    }
    return result;
}

std::expected<LayoutTable, FontError> readGpos(const Font& font) {
    const auto table = font.directory.find(tagOf("GPOS"));
    if (!table) {
        return std::unexpected(FontError::MissingTable);
    }
    // GPOS's Extension Positioning is lookup type 9.
    return LayoutTable::read(*table, 9);
}

} // namespace text
