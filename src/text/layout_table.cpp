#include "text/layout_table.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

namespace text {

namespace {

// majorVersion, minorVersion, scriptListOffset, featureListOffset, lookupListOffset; version 1.1 adds
// featureVariationsOffset (Offset32).
constexpr std::uint64_t headerSize = 10;
constexpr std::uint64_t version11HeaderSize = 14;
// FeatureVariations: majorVersion, minorVersion, featureVariationRecordCount (u32), then records of a
// conditionSetOffset and a featureTableSubstitutionOffset, both Offset32.
constexpr std::uint64_t featureVariationsHeaderSize = 8;
constexpr std::uint64_t featureVariationRecordSize = 8;
// A FeatureTableSubstitution: majorVersion, minorVersion, substitutionCount, then records of a featureIndex and an
// alternateFeatureOffset (Offset32).
constexpr std::uint64_t substitutionHeaderSize = 6;
constexpr std::uint64_t substitutionRecordSize = 6;
// Condition format 1: format, axisIndex, filterRangeMinValue, filterRangeMaxValue (F2DOT14).
constexpr std::uint64_t axisRangeConditionSize = 8;
constexpr std::uint16_t majorVersion = 1;
// A ScriptRecord or FeatureRecord: a tag and an Offset16.
constexpr std::uint64_t recordSize = 6;
// lookupOrderOffset, requiredFeatureIndex, featureIndexCount.
constexpr std::uint64_t langSysHeaderSize = 6;
constexpr std::uint16_t noRequiredFeature = 0xFFFF;
// A Script table's defaultLangSysOffset and langSysCount, then its LangSysRecords: a tag and an Offset16.
constexpr std::uint64_t scriptHeaderSize = 4;
constexpr std::uint32_t defaultLanguageTag = tagOf("dflt");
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

// A language system at an Offset16 from its Script table (#script-table, #language-system-table), its required
// feature and feature indices each naming a feature of the FeatureList; nothing when broken.
std::optional<base::ByteView> langSysAt(base::ByteView script, std::uint16_t offset, std::uint16_t featureCount) {
    const auto langSys = arrayTableAt(script, offset, langSysHeaderSize);
    if (!langSys) {
        return std::nullopt;
    }
    const std::uint16_t required = langSys->u16(2);
    if (required != noRequiredFeature && required >= featureCount) {
        return std::nullopt;
    }
    for (std::uint32_t feature = 0; feature < langSys->u16(4); ++feature) {
        if (langSys->u16(langSysHeaderSize + 2 * feature) >= featureCount) {
            return std::nullopt;
        }
    }
    return langSys;
}

// Each script's Script table holds its header and its LangSysRecords, and every language system it names, the
// default and each record's, is whole.
bool scriptsInside(base::ByteView scriptList, std::uint16_t featureCount) {
    for (std::uint32_t index = 0; index < countOf(scriptList); ++index) {
        const auto script = scriptList.sliceFrom(scriptList.u16(2 + recordSize * index + 4));
        if (!script || script->size() < scriptHeaderSize) {
            return false;
        }
        const std::uint16_t languageCount = script->u16(2);
        if (!script->slice(0, scriptHeaderSize + recordSize * languageCount)) {
            return false;
        }
        if (script->u16(0) != 0 && !langSysAt(*script, script->u16(0), featureCount)) {
            return false;
        }
        for (std::uint32_t language = 0; language < languageCount; ++language) {
            const std::uint16_t offset = script->u16(scriptHeaderSize + recordSize * language + 4);
            if (!langSysAt(*script, offset, featureCount)) {
                return false;
            }
        }
    }
    return true;
}

// The first LangSysRecord of the tag, as a linear search like the ScriptRecords'; nothing when none has it.
std::optional<base::ByteView> languageRecord(base::ByteView script, std::uint32_t languageTag) {
    for (std::uint32_t index = 0; index < script.u16(2); ++index) {
        const std::uint64_t at = scriptHeaderSize + recordSize * index;
        if (script.u32(at) == languageTag) {
            return *script.sliceFrom(script.u16(at + 4));
        }
    }
    return std::nullopt;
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

// A condition set holds at the default instance, every axis at its default, normalized 0: each condition of format 1
// has 0 in its range (chapter2 #condition-table-format-1-font-variation-axis-range). HarfBuzz also evaluates formats 2
// to 5, a proposed extension the OpenType spec does not list; here, as for any unknown format, they do not hold.
// Nothing when the set is broken.
std::optional<bool> holdsAtDefault(base::ByteView conditionSet) {
    if (conditionSet.size() < 2 || !conditionSet.slice(0, 2 + 4 * std::uint64_t{conditionSet.u16(0)})) {
        return std::nullopt;
    }
    bool holds = true;
    for (std::uint32_t index = 0; index < conditionSet.u16(0); ++index) {
        const auto condition = conditionSet.sliceFrom(conditionSet.u32(2 + 4 * std::uint64_t{index}));
        if (!condition || condition->size() < 2) {
            return std::nullopt;
        }
        if (condition->u16(0) != 1) {
            holds = false;
            continue;
        }
        if (condition->size() < axisRangeConditionSize) {
            return std::nullopt;
        }
        holds = holds && condition->i16(4) <= 0 && 0 <= condition->i16(6);
    }
    return holds;
}

// A FeatureTableSubstitution whose records each name a feature of the FeatureList and an alternate Feature table
// holding its lookup indices, each naming a lookup of the LookupList.
bool substitutionInside(base::ByteView substitution, std::uint16_t featureCount, std::uint16_t lookupCount) {
    if (substitution.size() < substitutionHeaderSize || substitution.u16(0) != 1) {
        return false;
    }
    const std::uint16_t count = substitution.u16(4);
    if (!substitution.slice(0, substitutionHeaderSize + substitutionRecordSize * count)) {
        return false;
    }
    for (std::uint32_t index = 0; index < count; ++index) {
        const std::uint64_t at = substitutionHeaderSize + substitutionRecordSize * index;
        if (substitution.u16(at) >= featureCount) {
            return false;
        }
        const auto feature = substitution.sliceFrom(substitution.u32(at + 2));
        if (!feature || feature->size() < featureHeaderSize ||
            !feature->slice(0, featureHeaderSize + 2 * std::uint64_t{feature->u16(2)})) {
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

// The FeatureTableSubstitution of the first FeatureVariationRecord whose conditions hold at the default instance, as
// HarfBuzz picks one with no coordinates set (FeatureVariations::find_index); every record checked whole first.
// Nothing for none, a null offset, or a broken table: HarfBuzz's sanitizer drops a broken one, leaving the table.
std::optional<base::ByteView> defaultSubstitution(base::ByteView table, std::uint32_t offset,
                                                  std::uint16_t featureCount, std::uint16_t lookupCount) {
    if (offset == 0) {
        return std::nullopt;
    }
    const auto variations = table.sliceFrom(offset);
    if (!variations || variations->size() < featureVariationsHeaderSize || variations->u16(0) != 1) {
        return std::nullopt;
    }
    const std::uint32_t count = variations->u32(4);
    if (!variations->slice(0, featureVariationsHeaderSize + featureVariationRecordSize * std::uint64_t{count})) {
        return std::nullopt;
    }
    std::optional<base::ByteView> chosen;
    for (std::uint32_t index = 0; index < count; ++index) {
        const std::uint64_t at = featureVariationsHeaderSize + featureVariationRecordSize * std::uint64_t{index};
        const auto conditions = variations->sliceFrom(variations->u32(at));
        const auto substitution = variations->sliceFrom(variations->u32(at + 4));
        if (!conditions || !substitution || !substitutionInside(*substitution, featureCount, lookupCount)) {
            return std::nullopt;
        }
        const auto holds = holdsAtDefault(*conditions);
        if (!holds) {
            return std::nullopt;
        }
        if (*holds && !chosen) {
            chosen = substitution;
        }
    }
    return chosen;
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

std::optional<std::uint16_t> LanguageSystem::requiredFeature() const {
    if (table.size() == 0 || table.u16(2) == noRequiredFeature) {
        return std::nullopt;
    }
    return table.u16(2);
}

std::uint16_t LanguageSystem::featureCount() const {
    return table.size() == 0 ? 0 : table.u16(4);
}

std::uint16_t LanguageSystem::featureIndex(std::uint16_t entry) const {
    if (entry >= featureCount()) {
        throw std::out_of_range("a feature entry past the language system's");
    }
    return table.u16(langSysHeaderSize + 2 * std::uint64_t{entry});
}

LayoutTable::LayoutTable(base::ByteView scriptList, base::ByteView featureList, base::ByteView lookupList,
                         std::optional<base::ByteView> substitution, std::uint16_t extensionType)
    : scriptList(scriptList), featureList(featureList), lookupList(lookupList), substitution(substitution),
      extensionType(extensionType), lookupTotal(countOf(lookupList)) {}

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
    std::uint32_t variationsOffset = 0;
    if (header->u16(2) >= 1) {
        const auto version11 = table.slice(0, version11HeaderSize);
        if (!version11) {
            return std::unexpected(FontError::BadLayoutTable);
        }
        variationsOffset = version11->u32(10);
    }
    const auto substitution = defaultSubstitution(table, variationsOffset, countOf(*features), countOf(*lookups));
    return LayoutTable(*scripts, *features, *lookups, substitution, extensionType);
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

std::optional<std::uint32_t> LayoutTable::chosenScript(std::uint32_t scriptTag) const {
    for (std::uint32_t tag : {scriptTag, tagOf("DFLT"), tagOf("dflt"), tagOf("latn")}) {
        if (hasScript(tag)) {
            return tag;
        }
    }
    return std::nullopt;
}

// Every language system was checked when the table was read.
LanguageSystem LayoutTable::languageSystem(std::uint32_t scriptTag, std::uint32_t languageTag) const {
    const auto scriptTable = script(scriptTag);
    if (!scriptTable) {
        return LanguageSystem();
    }
    if (languageTag != 0) {
        if (const auto record = languageRecord(*scriptTable, languageTag)) {
            return LanguageSystem(*record);
        }
    }
    if (const auto record = languageRecord(*scriptTable, defaultLanguageTag)) {
        return LanguageSystem(*record);
    }
    if (scriptTable->u16(0) == 0) {
        return LanguageSystem();
    }
    return LanguageSystem(*scriptTable->sliceFrom(scriptTable->u16(0)));
}

std::optional<std::uint16_t> LayoutTable::featureIndex(const LanguageSystem& languageSystem,
                                                       std::uint32_t featureTag) const {
    for (std::uint16_t entry = 0; entry < languageSystem.featureCount(); ++entry) {
        const std::uint16_t index = languageSystem.featureIndex(entry);
        if (this->featureTag(index) == featureTag) {
            return index;
        }
    }
    return std::nullopt;
}

// Indices come from a language system, checked against the FeatureList when the table was read; any other is the
// caller's bug.
std::uint32_t LayoutTable::featureTag(std::uint16_t featureIndex) const {
    if (featureIndex >= countOf(featureList)) {
        throw std::out_of_range("a feature index past the FeatureList");
    }
    return featureList.u32(2 + recordSize * featureIndex);
}

// The default instance's alternate Feature table when its FeatureVariations substitutes one (records sorted by feature
// index, the first of the index taken), else the FeatureList's; both checked when the table was read.
base::ByteView LayoutTable::featureTable(std::uint16_t featureIndex) const {
    static_cast<void>(featureTag(featureIndex));
    if (substitution) {
        for (std::uint32_t index = 0; index < substitution->u16(4); ++index) {
            const std::uint64_t at = substitutionHeaderSize + substitutionRecordSize * index;
            if (substitution->u16(at) == featureIndex) {
                return *substitution->sliceFrom(substitution->u32(at + 2));
            }
        }
    }
    return *featureList.sliceFrom(featureList.u16(2 + recordSize * featureIndex + 4));
}

std::vector<std::uint16_t> LayoutTable::featureLookups(std::uint16_t featureIndex) const {
    const base::ByteView feature = featureTable(featureIndex);
    std::vector<std::uint16_t> lookups;
    lookups.reserve(feature.u16(2));
    for (std::uint32_t lookup = 0; lookup < feature.u16(2); ++lookup) {
        lookups.push_back(feature.u16(featureHeaderSize + 2 * lookup));
    }
    return lookups;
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

std::expected<base::ByteView, FontError> subtableTableAt(base::ByteView subtable, std::uint64_t offsetAt) {
    const std::uint16_t offset = subtable.u16(offsetAt);
    const auto table = offset == 0 ? std::nullopt : subtable.sliceFrom(offset);
    if (!table) {
        return std::unexpected(FontError::BadLookup);
    }
    return *table;
}

std::expected<Coverage, FontError> coverageAt(base::ByteView subtable, std::uint64_t offsetAt) {
    const auto table = subtableTableAt(subtable, offsetAt);
    if (!table) {
        return std::unexpected(table.error());
    }
    return Coverage::read(*table);
}

std::expected<ClassDef, FontError> classDefAt(base::ByteView subtable, std::uint64_t offsetAt) {
    const auto table = subtableTableAt(subtable, offsetAt);
    if (!table) {
        return std::unexpected(table.error());
    }
    return ClassDef::read(*table);
}

std::expected<LayoutTable, FontError> readGsub(const Font& font) {
    const auto table = font.directory.find(tagOf("GSUB"));
    if (!table) {
        return std::unexpected(FontError::MissingTable);
    }
    // GSUB's Extension Substitution is lookup type 7.
    return LayoutTable::read(*table, 7);
}

} // namespace text
