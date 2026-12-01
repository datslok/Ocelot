#pragma once

#include "text/draw_text.h"
#include "text/font.h"
#include "text/glyph_cache.h"
#include "text/glyph_data.h"
#include "text/line_metrics.h"
#include "text/shaper.h"

#include <cstdint>
#include <memory>
#include <span>

namespace text {

// A font file's bytes, held however its owner holds them: a mapped file, a vector in a test, later a download.
class FontFile {
public:
    virtual ~FontFile() = default;
    virtual std::span<const std::uint8_t> bytes() const = 0;
};

/*
 * One face of a font file opened for shaping and drawing, everything read from it kept together: the font, glyphs
 * and shaper view the file's bytes, which it owns, so they stay valid as long as it. Shaped Latin with the script's
 * default language system, as HarfBuzz with no language given (pages have no language yet). Costs the file (mapped,
 * not read, for a system font), the glyph offsets and the shaper's lookups.
 */
class LoadedFace {
public:
    // The face at faceIndex, with id for the glyph cache, which tells faces apart by it; null when there is no file,
    // or the face does not open or shape (a CFF font).
    static std::unique_ptr<LoadedFace> open(std::unique_ptr<FontFile> file, std::uint32_t faceIndex, FaceId id);

    LoadedFace(const LoadedFace&) = delete;
    LoadedFace& operator=(const LoadedFace&) = delete;

    const Font& font() const {
        return openedFont;
    }
    // Shaping keeps scratch space in the shaper, so it is not const.
    Shaper& shaper() {
        return latinShaper;
    }
    std::uint16_t unitsPerEm() const {
        return openedFont.head.unitsPerEm;
    }
    const FontLineMetrics& lineMetrics() const {
        return metrics;
    }
    DrawnFace drawn() const {
        return {.id = faceId, .glyphs = glyphs, .unitsPerEm = unitsPerEm(), .lineMetrics = metrics};
    }

private:
    LoadedFace(std::unique_ptr<FontFile> file, const Font& font, GlyphData glyphData, Shaper shaper, FaceId id);

    std::unique_ptr<FontFile> fontFile;
    Font openedFont;
    GlyphData glyphs;
    Shaper latinShaper;
    FontLineMetrics metrics;
    FaceId faceId;
};

} // namespace text
