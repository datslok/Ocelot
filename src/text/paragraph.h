#pragma once

#include "text/shaper.h"

#include <compare>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace text {

// One line of a filled paragraph. Text positions are UTF-16 code units, the end past the spaces and newline the line
// ends with, which hang: they are left out of its width and not drawn, the glyphs from contentGlyphEnd to glyphEnd.
struct ParagraphLine {
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    std::uint32_t glyphStart = 0;
    std::uint32_t contentGlyphEnd = 0;
    std::uint32_t glyphEnd = 0;
    // Font units, without the hanging glyphs.
    std::int64_t width = 0;

    auto operator<=>(const ParagraphLine&) const = default;
};

// A paragraph of one font, left to right: shaped once and its break opportunities found once, in font units, so a new
// width or size only refills it (docs/research/PARAGRAPH.md). Costs its text, its glyphs and 8 bytes a break.
class Paragraph {
public:
    // Text past 2^31 code units is the caller's bug and throws std::length_error.
    Paragraph(std::u16string text, Shaper& shaper, std::uint16_t unitsPerEm);

    // Its lines at a width and font size in pixels into out, cleared first, each as full as fits (CSS's default
    // `text-wrap: wrap`); a word wider than the width overflows on a line of its own. A size of 0 or less is the
    // caller's bug and throws std::invalid_argument. Empty text has no lines.
    void fill(float width, float pixelSize, std::vector<ParagraphLine>& out) const;

    std::span<const char16_t> text() const {
        return paragraphText;
    }

    std::span<const ShapedGlyph> glyphs() const {
        return shapedGlyphs;
    }

private:
    struct Break {
        std::uint32_t position = 0;
        bool mandatory = false;
    };

    std::u16string paragraphText;
    std::vector<ShapedGlyph> shapedGlyphs;
    std::vector<Break> breaks;
    std::uint16_t unitsPerEm;
};

} // namespace text
