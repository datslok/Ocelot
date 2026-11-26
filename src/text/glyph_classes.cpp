#include "text/glyph_classes.h"

namespace text {

namespace {

// Version 1.0's header (#gdef-header-version-10): majorVersion, minorVersion, glyphClassDefOffset, attachListOffset,
// ligCaretListOffset, markAttachClassDefOffset. Later minor versions add fields after it, which we do not read.
constexpr std::uint64_t headerSize = 12;
constexpr std::uint16_t majorVersion = 1;

} // namespace

std::expected<ClassDef, FontError> readGlyphClasses(const Font& font) {
    const auto table = font.directory.find(tagOf("GDEF"));
    if (!table) {
        return ClassDef();
    }
    const auto header = table->slice(0, headerSize);
    if (!header || header->u16(0) != majorVersion) {
        return std::unexpected(FontError::BadGdef);
    }
    // "Offset to class definition table for glyph type, from beginning of GDEF header (may be NULL)." Without this
    // check the header itself would read as a format 1 table of glyphClassDefOffset, 0, glyphs: the same answer by
    // chance of its layout, so said here rather than relied on.
    const std::uint16_t glyphClassDefOffset = header->u16(4);
    if (glyphClassDefOffset == 0) {
        return ClassDef();
    }
    const auto fromOffset = table->sliceFrom(glyphClassDefOffset);
    if (!fromOffset) {
        return std::unexpected(FontError::BadClassDef);
    }
    return ClassDef::read(*fromOffset);
}

} // namespace text
