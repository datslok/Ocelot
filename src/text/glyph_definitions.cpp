#include "text/glyph_definitions.h"

#include "text/layout_table.h"
#include "unicode/general_category.h"

#include <utility>

namespace text {

namespace {

// Version 1.0's header (#gdef-header-version-10): majorVersion, minorVersion, glyphClassDefOffset, attachListOffset,
// ligCaretListOffset, markAttachClassDefOffset. Version 1.2 adds markGlyphSetsDefOffset; later fields are not read.
constexpr std::uint64_t headerSize = 12;
constexpr std::uint64_t version12HeaderSize = 14;
constexpr std::uint16_t majorVersion = 1;
constexpr std::uint16_t glyphClassDefAt = 4;
constexpr std::uint16_t markAttachClassDefAt = 10;
constexpr std::uint16_t markGlyphSetsDefAt = 12;
// MarkGlyphSets (#mark-glyph-sets-table): format, markGlyphSetCount, then an Offset32 a set.
constexpr std::uint64_t markGlyphSetsHeaderSize = 4;

// The class definition at the header's Offset16, one listing no glyph for a null offset: "from beginning of GDEF
// header (may be NULL)". Without the null check the header itself would be read as a table.
std::expected<ClassDef, FontError> optionalClassDefAt(base::ByteView gdef, std::uint64_t offsetAt) {
    const std::uint16_t offset = gdef.u16(offsetAt);
    if (offset == 0) {
        return ClassDef();
    }
    const auto fromOffset = gdef.sliceFrom(offset);
    if (!fromOffset) {
        return std::unexpected(FontError::BadClassDef);
    }
    return ClassDef::read(*fromOffset);
}

// Version 1.2's mark glyph sets: format 1, each set's Coverage at an Offset32 "from the start of the MarkGlyphSets
// table". None for a null offset or an earlier version.
std::expected<std::vector<Coverage>, FontError> markGlyphSetsAt(base::ByteView gdef, std::uint16_t offset) {
    std::vector<Coverage> sets;
    if (offset == 0) {
        return sets;
    }
    const auto table = gdef.sliceFrom(offset);
    if (!table || table->size() < markGlyphSetsHeaderSize || table->u16(0) != 1) {
        return std::unexpected(FontError::BadGdef);
    }
    const std::uint16_t setCount = table->u16(2);
    if (!table->slice(0, markGlyphSetsHeaderSize + 4 * std::uint64_t{setCount})) {
        return std::unexpected(FontError::BadGdef);
    }
    sets.reserve(setCount);
    for (std::uint32_t index = 0; index < setCount; ++index) {
        const auto fromOffset = table->sliceFrom(table->u32(markGlyphSetsHeaderSize + 4 * std::uint64_t{index}));
        if (!fromOffset) {
            return std::unexpected(FontError::BadCoverage);
        }
        const auto coverage = Coverage::read(*fromOffset);
        if (!coverage) {
            return std::unexpected(coverage.error());
        }
        sets.push_back(*coverage);
    }
    return sets;
}

} // namespace

// The spec's order (chapter2 #lookup-flag): a class the flag ignores is skipped; a mark is then skipped by
// IGNORE_MARKS, which "supersedes any mark filtering set or mark attachment class", else by a mark filtering set
// that does not hold it, which "supersedes any mark attachment class", else by an attachment class other than the
// flag's. HarfBuzz checks in the same order (check_glyph_property, match_properties_mark). A set index past the sets
// holds no glyph, as HarfBuzz reads it, so its marks are all skipped.
bool GlyphDefinitions::skips(std::uint16_t glyph, GlyphProperties properties, std::uint16_t lookupFlag,
                             std::uint16_t markFilteringSet) const {
    const GlyphClass glyphClass = properties.glyphClass;
    if (glyphClass == GlyphClass::Base) {
        return (lookupFlag & lookupFlag::ignoreBaseGlyphs) != 0;
    }
    if (glyphClass == GlyphClass::Ligature) {
        return (lookupFlag & lookupFlag::ignoreLigatures) != 0;
    }
    if (glyphClass != GlyphClass::Mark) {
        return false;
    }
    if ((lookupFlag & lookupFlag::ignoreMarks) != 0) {
        return true;
    }
    if ((lookupFlag & lookupFlag::useMarkFilteringSet) != 0) {
        return markFilteringSet >= markGlyphSets.size() || !markGlyphSets[markFilteringSet].indexOf(glyph);
    }
    const std::uint16_t attachmentClass = (lookupFlag & lookupFlag::markAttachmentTypeMask) >> 8;
    return attachmentClass != 0 && properties.markAttachClass != attachmentClass;
}

// The attachment class read for marks alone, as HarfBuzz's: skips reads it for nothing else, and a second search for
// every glyph was half the cost.
GlyphProperties GlyphDefinitions::propertiesOf(std::uint16_t glyph) const {
    const auto glyphClass = static_cast<GlyphClass>(glyphClasses.classOf(glyph));
    if (glyphClass != GlyphClass::Mark) {
        return {.glyphClass = glyphClass};
    }
    return {.glyphClass = glyphClass, .markAttachClass = markAttachClasses.classOf(glyph)};
}

GlyphProperties synthesizedProperties(char32_t codePoint, bool defaultIgnorable) {
    const bool mark = unicode::generalCategory(codePoint) == unicode::GeneralCategory::Mn && !defaultIgnorable;
    return {.glyphClass = mark ? GlyphClass::Mark : GlyphClass::Base};
}

std::expected<GlyphDefinitions, FontError> readGlyphDefinitions(const Font& font) {
    const auto table = font.directory.find(tagOf("GDEF"));
    if (!table) {
        return GlyphDefinitions();
    }
    const auto header = table->slice(0, headerSize);
    if (!header || header->u16(0) != majorVersion) {
        return std::unexpected(FontError::BadGdef);
    }
    // markGlyphSetsDefOffset is there from minor version 2 (#gdef-header-version-12).
    std::uint16_t markGlyphSetsOffset = 0;
    if (header->u16(2) >= 2) {
        const auto version12 = table->slice(0, version12HeaderSize);
        if (!version12) {
            return std::unexpected(FontError::BadGdef);
        }
        markGlyphSetsOffset = version12->u16(markGlyphSetsDefAt);
    }
    auto glyphClasses = optionalClassDefAt(*table, glyphClassDefAt);
    auto markAttachClasses = optionalClassDefAt(*table, markAttachClassDefAt);
    auto markGlyphSets = markGlyphSetsAt(*table, markGlyphSetsOffset);
    if (!glyphClasses) {
        return std::unexpected(glyphClasses.error());
    }
    if (!markAttachClasses) {
        return std::unexpected(markAttachClasses.error());
    }
    if (!markGlyphSets) {
        return std::unexpected(markGlyphSets.error());
    }
    return GlyphDefinitions{
        .glyphClasses = *glyphClasses,
        .markAttachClasses = *markAttachClasses,
        .markGlyphSets = std::move(*markGlyphSets),
        .hasGlyphClasses = table->u16(glyphClassDefAt) != 0,
    };
}

} // namespace text
