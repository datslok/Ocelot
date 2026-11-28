#include "text/line_metrics.h"

#include <cmath>
#include <cstdlib>

namespace text {

namespace {

// USE_TYPO_METRICS, https://learn.microsoft.com/en-us/typography/opentype/spec/os2#fsselection
constexpr std::uint16_t useTypoMetrics = 1u << 7;

// The size of a value stored unsigned that some fonts mean signed, as DirectWrite reads it.
std::uint16_t sizeOfSigned(std::uint16_t value) {
    return static_cast<std::uint16_t>(std::abs(static_cast<std::int16_t>(value)));
}

} // namespace

// DirectWrite's rule as Wine reimplements it (opentype_get_font_metrics, dlls/dwrite/opentype.c), its casts kept so
// odd fonts read as DirectWrite reads them: lineMetricsMatchDirectWriteOnSystemFonts checks it against Windows.
FontLineMetrics fontLineMetrics(const Font& font) {
    const Hhea& hhea = font.hhea;
    if (!font.os2) {
        return {.ascent = static_cast<std::uint16_t>(hhea.ascender), .descent = sizeOfSigned(hhea.descender)};
    }
    const Os2& os2 = *font.os2;
    if ((os2.fsSelection & useTypoMetrics) != 0) {
        return {.ascent = static_cast<std::uint16_t>(os2.sTypoAscender),
                .descent = static_cast<std::uint16_t>(os2.sTypoDescender < 0 ? -os2.sTypoDescender : 0),
                .lineGap = os2.sTypoLineGap};
    }
    const std::uint16_t ascent = os2.usWinAscent;
    const std::uint16_t descent = sizeOfSigned(os2.usWinDescent);
    // "Line gap is estimated using two sets of ascender/descender values and 'hhea' line gap"; Wine reads hhea's
    // ascender and gap unsigned.
    const std::int32_t gap = static_cast<std::uint16_t>(hhea.ascender) + sizeOfSigned(hhea.descender) +
                             static_cast<std::uint16_t>(hhea.lineGap) - ascent - descent;
    return {.ascent = ascent, .descent = descent, .lineGap = static_cast<std::int16_t>(gap > 0 ? gap : 0)};
}

// Skia scales DirectWrite's values by size / unitsPerEm (SkScalerContext_DW::generateFontMetrics); Blink rounds
// ascent and descent by SkScalarRoundToScalar, floor(x + 0.5) (FontMetrics::AscentDescentWithHacks; the fractions
// it keeps for tiny fonts are canvas's only), and makes the line spacing lroundf of each part
// (SimpleFontData::PlatformInit).
PixelLineMetrics pixelLineMetrics(const FontLineMetrics& metrics, std::uint16_t unitsPerEm, float pixelSize) {
    const auto scaled = [&](float units) { return pixelSize * units / unitsPerEm; };
    const auto ascent = static_cast<int>(std::floor(scaled(metrics.ascent) + 0.5f));
    const auto descent = static_cast<int>(std::floor(scaled(metrics.descent) + 0.5f));
    const auto lineGap = static_cast<int>(std::lround(scaled(metrics.lineGap)));
    return {.ascent = ascent, .descent = descent, .lineHeight = ascent + descent + lineGap};
}

} // namespace text
