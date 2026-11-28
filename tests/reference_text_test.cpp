#include "font_dump.h"
#include "opened_font.h"
#include "reference_picture.h"
#include "test.h"
#include "text_line.h"

#include "base/pixel_buffer.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"
#include "text/shaper.h"

#include <cstdint>

// Reference pictures of text in DejaVu Sans, the same font file on every machine: a line at 9, 12, 16 and 24 px,
// light on dark and dark on light, shaped, drawn through the glyph cache and Chromium on Windows' gamma and contrast.
// They change only when the shaper, the rasterizer or its blending does; then the new pictures are looked at and saved
// again.

namespace {

constexpr int pictureWidth = 300;
constexpr int pictureHeight = 116;
constexpr std::int32_t left = 8;

// Each size with its baseline, the lines spaced by their size.
struct Line {
    std::uint32_t pixels;
    std::int32_t baseline;
};
constexpr Line lines[] = {{.pixels = 9, .baseline = 16},
                          {.pixels = 12, .baseline = 36},
                          {.pixels = 16, .baseline = 62},
                          {.pixels = 24, .baseline = 100}};

base::PixelBuffer textPicture(base::Pixel background, base::Pixel color) {
    const test::OpenedFont dejaVu(test::dejaVuSans);
    text::GlyphCache cache(1 << 20);
    const text::MaskGamma gamma(0, 1);
    text::Shaper shaper = dejaVu.latinShaper();
    base::PixelBuffer picture(pictureWidth, pictureHeight);
    picture.fill(picture.bounds(), background);
    for (const Line& line : lines) {
        test::drawTextLine(picture, dejaVu, shaper, 0, u"Hamburgefonstiv 0123",
                           {.pixelSize = static_cast<float>(line.pixels), .color = color}, left, line.baseline, cache,
                           gamma);
    }
    return picture;
}

} // namespace

// Ocelot's dark canvas, #121212, with light grey text.
TEST(referenceTextLightOnDark) {
    CHECK_REFERENCE(textPicture(base::rgb(0x12, 0x12, 0x12), base::rgb(0xE8, 0xE8, 0xE8)), "text_light_on_dark");
}

TEST(referenceTextDarkOnLight) {
    CHECK_REFERENCE(textPicture(base::rgb(255, 255, 255), base::rgb(0, 0, 0)), "text_dark_on_light");
}
