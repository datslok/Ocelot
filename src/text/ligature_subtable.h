#pragma once

#include "base/byte_view.h"
#include "text/coverage.h"
#include "text/font_error.h"
#include "text/glyph_digest.h"

#include <cstdint>
#include <expected>
#include <optional>

namespace text {

// One Ligature table (https://learn.microsoft.com/en-us/typography/opentype/spec/gsub#ligature-substitution-format-1):
// the glyph it makes and its components, the first being the covered glyph. Views bytes checked when read.
class Ligature {
public:
    Ligature(std::uint16_t glyph, base::ByteView laterComponents, std::uint16_t componentCount)
        : ligatureGlyph(glyph), laterComponents(laterComponents), count(componentCount) {}

    std::uint16_t glyph() const {
        return ligatureGlyph;
    }

    // componentCount, the first component included; 0 in a broken font, a ligature that matches nothing.
    std::uint16_t componentCount() const {
        return count;
    }

    // The component at index 1 to componentCount() - 1, in writing order.
    std::uint16_t component(std::uint16_t index) const {
        return laterComponents.u16(2 * (std::size_t(index) - 1));
    }

private:
    std::uint16_t ligatureGlyph = 0;
    base::ByteView laterComponents;
    std::uint16_t count = 0;
};

// A LigatureSet: the ligatures starting with one glyph, "ordered by preference", tried in that order.
class LigatureSet {
public:
    explicit LigatureSet(base::ByteView table) : table(table) {}

    std::uint16_t size() const {
        return table.u16(0);
    }

    Ligature ligature(std::uint16_t index) const;

private:
    base::ByteView table;
};

// A ligature substitution subtable, format 1, checked whole when read: a LigatureSet a covered glyph, every Ligature
// inside the table, every ligature glyph among the font's. Views the font file's bytes, which must outlive it.
class LigatureSubtable {
public:
    // The subtable from its start to the end of its table, as LayoutTable::lookup gives it; numGlyphs is maxp's.
    static std::expected<LigatureSubtable, FontError> read(base::ByteView subtable, std::uint16_t numGlyphs);

    // The ligatures starting with the glyph; nothing when the subtable does not cover it. The digest answers first,
    // as in SubstitutionSubtable.
    std::optional<LigatureSet> setFor(std::uint16_t glyph) const;

    // The glyphs it may cover: its Coverage's digest.
    const GlyphDigest& coveredGlyphs() const {
        return covered;
    }

    // Every ligature's second component (HarfBuzz's collect_second_glyphs); every glyph when a ligature has fewer
    // than two components, as one matches with no second glyph.
    const GlyphDigest& secondGlyphs() const {
        return seconds;
    }

private:
    LigatureSubtable(base::ByteView table, Coverage coverage);

    base::ByteView table;
    Coverage coverage;
    GlyphDigest covered;
    GlyphDigest seconds;
};

} // namespace text
