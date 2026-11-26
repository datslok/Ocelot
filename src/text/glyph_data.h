#pragma once

#include "base/byte_view.h"
#include "text/font.h"
#include "text/font_error.h"
#include "text/glyph_outline.h"

#include <cstdint>
#include <expected>
#include <optional>

namespace text {

// https://learn.microsoft.com/en-us/typography/opentype/spec/hmtx
struct HorizontalMetrics {
    std::uint16_t advanceWidth = 0;
    std::int16_t leftSideBearing = 0;
};

// A font's glyphs: loca, glyf and hmtx (https://learn.microsoft.com/en-us/typography/opentype/spec/glyf). The table
// sizes are checked when read; each glyph only when it is asked for, as text draws tens of glyphs of fonts holding
// thousands (docs/architecture/text.md). Views the font file's bytes, which must outlive it.
class GlyphData {
public:
    static std::expected<GlyphData, FontError> read(const Font& font);

    // The glyph's outline into out, cleared first; out is left empty when the glyph is refused (BadGlyph,
    // GlyphTooComplex). A glyph past numGlyphs is the caller's bug and throws std::out_of_range.
    std::expected<void, FontError> outline(std::uint16_t glyph, GlyphOutline& out) const;

    // Glyphs past numberOfHMetrics share the last advance; past numGlyphs throws std::out_of_range.
    HorizontalMetrics metrics(std::uint16_t glyph) const;

    std::uint16_t numGlyphs() const {
        return glyphCount;
    }

private:
    GlyphData(base::ByteView loca, base::ByteView glyf, base::ByteView hmtx, bool longOffsets, std::uint16_t numGlyphs,
              std::uint16_t numberOfHMetrics);

    // The components one outline has used so far, against the limit in glyph_data.cpp.
    struct Budget {
        std::uint32_t components = 0;
    };

    // The glyph's bytes in glyf; nothing when loca's offsets for it are out of order or past glyf.
    std::optional<base::ByteView> glyphBytes(std::uint16_t glyph) const;
    std::expected<void, FontError> appendGlyph(std::uint16_t glyph, Budget& budget, GlyphOutline& out) const;
    std::expected<void, FontError> appendComposite(base::ByteView bytes, Budget& budget, GlyphOutline& out) const;
    void requireGlyph(std::uint16_t glyph) const;

    base::ByteView loca;
    base::ByteView glyf;
    base::ByteView hmtx;
    bool longOffsets = false;
    std::uint16_t glyphCount = 0;
    std::uint16_t numberOfHMetrics = 0;
};

} // namespace text
