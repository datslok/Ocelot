#pragma once

#include "base/byte_view.h"
#include "text/class_def.h"
#include "text/coverage.h"
#include "text/font.h"
#include "text/font_error.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

namespace text {

// The lookup flag bits (https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2#lookup-table).
namespace lookupFlag {
constexpr std::uint16_t rightToLeft = 0x0001;
constexpr std::uint16_t ignoreBaseGlyphs = 0x0002;
constexpr std::uint16_t ignoreLigatures = 0x0004;
constexpr std::uint16_t ignoreMarks = 0x0008;
constexpr std::uint16_t useMarkFilteringSet = 0x0010;
constexpr std::uint16_t markAttachmentTypeMask = 0xFF00;
} // namespace lookupFlag

// One lookup, its offsets followed: an extension lookup's type and subtables are those it points to. Each subtable is
// a view from its start to the end of the table, read by its type's reader, which checks it.
struct Lookup {
    std::uint16_t type = 0;
    std::uint16_t flag = 0;
    // Read only when the flag says useMarkFilteringSet.
    std::uint16_t markFilteringSet = 0;
    std::vector<base::ByteView> subtables;
};

// A language system (https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2#language-system-table): its
// required feature and its features, as indices into the FeatureList, checked when the table was read. One made by
// default lists none: what a script without the language system asked for, and without a default, gives.
class LanguageSystem {
public:
    LanguageSystem() = default;
    explicit LanguageSystem(base::ByteView table) : table(table) {}

    // The required feature's index; nothing for 0xFFFF, "if no required features".
    std::optional<std::uint16_t> requiredFeature() const;

    std::uint16_t featureCount() const;
    std::uint16_t featureIndex(std::uint16_t entry) const;

private:
    base::ByteView table;
};

// GPOS or GSUB's lists (https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2): scripts to language
// systems to features, features to lookups. The lists are checked whole when read, each lookup when asked for, so a
// broken lookup is dropped alone. Views the font file's bytes, which must outlive it.
class LayoutTable {
public:
    // The table's header and its three lists: every record inside its list, every language system's required
    // feature and feature indices inside the FeatureList, each feature's lookup indices inside the LookupList; else
    // BadLayoutTable. Version 1.1's FeatureVariations are taken at the default instance (no variation axes are set
    // yet), a broken one read as none. extensionType is the table's Extension lookup type: 9 in GPOS, 7 in GSUB.
    static std::expected<LayoutTable, FontError> read(base::ByteView table, std::uint16_t extensionType);

    // Whether the ScriptList has a record of the tag, whatever its features.
    bool hasScript(std::uint32_t scriptTag) const;

    // The script the table lists, else the first of DFLT, dflt and latn it lists, as HarfBuzz picks
    // (hb_ot_layout_table_select_script: dflt for fonts that misspell DFLT, latn for old fonts that put every
    // script's features there); nothing when none is.
    std::optional<std::uint32_t> chosenScript(std::uint32_t scriptTag) const;

    // The script's language system for the language tag (0 for none), else its record tagged dflt, else its default
    // language system, as hb_ot_layout_script_select_language2; one listing nothing when the script is not listed
    // or has none of those.
    LanguageSystem languageSystem(std::uint32_t scriptTag, std::uint32_t languageTag) const;

    // The index of the language system's first feature of the tag; HarfBuzz lets earlier entries win, "a linear
    // search, which seems to be what other implementations do" (hb_ot_layout_collect_features_map).
    std::optional<std::uint16_t> featureIndex(const LanguageSystem& languageSystem, std::uint32_t featureTag) const;

    // The tag of a feature a language system names.
    std::uint32_t featureTag(std::uint16_t featureIndex) const;

    // A feature's lookup indices, in its own order: its alternate's when the default instance's FeatureVariations
    // substitute it.
    std::vector<std::uint16_t> featureLookups(std::uint16_t featureIndex) const;

    std::uint16_t lookupCount() const {
        return lookupTotal;
    }

    // The lookup, its subtables inside the table; BadLookup when not. An index past lookupCount() is the caller's
    // bug and throws.
    std::expected<Lookup, FontError> lookup(std::uint16_t index) const;

private:
    LayoutTable(base::ByteView scriptList, base::ByteView featureList, base::ByteView lookupList,
                std::optional<base::ByteView> substitution, std::uint16_t extensionType);

    // The Script table of the tag's first record; nothing when none has the tag.
    std::optional<base::ByteView> script(std::uint32_t scriptTag) const;
    base::ByteView featureTable(std::uint16_t featureIndex) const;

    base::ByteView scriptList;
    base::ByteView featureList;
    base::ByteView lookupList;
    // The FeatureTableSubstitution of the default instance, when one holds.
    std::optional<base::ByteView> substitution;
    std::uint16_t extensionType = 0;
    std::uint16_t lookupTotal = 0;
};

// The table at the Offset16 read at offsetAt in a lookup's subtable, from the subtable's start. The spec gives the
// offsets subtables hold (Coverage, ClassDef, Sequence) no null; read from the subtable's own start one would see its
// header as a table, so it is refused (BadLookup), as is one past the end.
std::expected<base::ByteView, FontError> subtableTableAt(base::ByteView subtable, std::uint64_t offsetAt);

// The Coverage or ClassDef at the Offset16 read at offsetAt, as subtableTableAt finds it, read and checked.
std::expected<Coverage, FontError> coverageAt(base::ByteView subtable, std::uint64_t offsetAt);
std::expected<ClassDef, FontError> classDefAt(base::ByteView subtable, std::uint64_t offsetAt);

// The font's GPOS lists; MissingTable when it has none.
std::expected<LayoutTable, FontError> readGpos(const Font& font);

// The font's GSUB lists; MissingTable when it has none.
std::expected<LayoutTable, FontError> readGsub(const Font& font);

} // namespace text
