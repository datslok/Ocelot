#include "text/shaper.h"

#include "base/utf16.h"

#include <limits>
#include <stdexcept>
#include <utility>

namespace text {

namespace {

constexpr char32_t replacementCharacter = 0xFFFD;

} // namespace

std::expected<Shaper, FontError> Shaper::read(const Font& font, std::uint32_t scriptTag) {
    auto map = readCharacterMap(font);
    if (!map) {
        return std::unexpected(map.error());
    }
    auto glyphs = GlyphData::read(font);
    if (!glyphs) {
        return std::unexpected(glyphs.error());
    }
    return Shaper(std::move(*map), std::move(*glyphs), Kerning::read(font, scriptTag));
}

Shaper::Shaper(CharacterMap map, GlyphData glyphs, Kerning kerning)
    : map(std::move(map)), glyphs(std::move(glyphs)), kerning(std::move(kerning)) {}

void Shaper::shape(std::span<const char16_t> run, std::vector<ShapedGlyph>& out) {
    // Clusters are 32 bits, as HarfBuzz's: a run is a piece of one text node, far shorter.
    if (run.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error("a run of more than 2^32 code units");
    }
    out.clear();
    glyphIds.clear();
    for (std::size_t position = 0; position < run.size();) {
        const base::CodePointRead read = base::codePointAt(run, position);
        const char32_t codePoint = base::isSurrogate(read.codePoint) ? replacementCharacter : read.codePoint;
        const std::uint16_t glyph = map.glyphFor(codePoint);
        glyphIds.push_back(glyph);
        out.push_back({
            .glyph = glyph,
            .cluster = static_cast<std::uint32_t>(position),
            .xAdvance = glyphs.metrics(glyph).advanceWidth,
        });
        position += read.length;
    }

    adjustments.assign(glyphIds.size(), ValueRecord{});
    kerning.apply(glyphIds, adjustments);
    // Horizontal text: yAdvance moves the pen down, which nothing horizontal does (HarfBuzz drops it too).
    for (std::size_t index = 0; index < out.size(); ++index) {
        out[index].xAdvance += adjustments[index].xAdvance;
        out[index].xOffset += adjustments[index].xPlacement;
        out[index].yOffset += adjustments[index].yPlacement;
    }
}

} // namespace text
