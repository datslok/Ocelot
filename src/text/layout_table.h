#pragma once

#include "base/byte_view.h"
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

// GPOS or GSUB's lists (https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2): scripts to language
// systems to features, features to lookups. The lists are checked whole when read, each lookup when asked for, so a
// broken lookup is dropped alone. Views the font file's bytes, which must outlive it.
class LayoutTable {
public:
    // The table's header and its three lists: every record inside its list, each default language system's feature
    // indices inside the FeatureList, each feature's lookup indices inside the LookupList; else BadLayoutTable.
    // extensionType is the table's Extension lookup type: 9 in GPOS, 7 in GSUB.
    static std::expected<LayoutTable, FontError> read(base::ByteView table, std::uint16_t extensionType);

    // The lookups the script's default language system runs for the feature, every such feature joined, in
    // LookupList order, each once: the order the spec runs them in. None for a script the table does not list.
    std::vector<std::uint16_t> lookupIndices(std::uint32_t scriptTag, std::uint32_t featureTag) const;

    // Whether the ScriptList has a record of the tag, whatever its features.
    bool hasScript(std::uint32_t scriptTag) const;

    // Whether the script's default language system lists a feature of the tag, whatever its lookups: what HarfBuzz
    // asks before using the kern table (docs/research/KERNING.md).
    bool hasFeature(std::uint32_t scriptTag, std::uint32_t featureTag) const;

    std::uint16_t lookupCount() const {
        return lookupTotal;
    }

    // The lookup, its subtables inside the table; BadLookup when not. An index past lookupCount() is the caller's
    // bug and throws.
    std::expected<Lookup, FontError> lookup(std::uint16_t index) const;

private:
    LayoutTable(base::ByteView scriptList, base::ByteView featureList, base::ByteView lookupList,
                std::uint16_t extensionType);

    // The Script table of the tag's first record; nothing when none has the tag.
    std::optional<base::ByteView> script(std::uint32_t scriptTag) const;
    std::vector<base::ByteView> features(std::uint32_t scriptTag, std::uint32_t featureTag) const;

    base::ByteView scriptList;
    base::ByteView featureList;
    base::ByteView lookupList;
    std::uint16_t extensionType = 0;
    std::uint16_t lookupTotal = 0;
};

// The font's GPOS lists; MissingTable when it has none.
std::expected<LayoutTable, FontError> readGpos(const Font& font);

} // namespace text
