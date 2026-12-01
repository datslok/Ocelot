#include "test.h"

#include "base/pixel_buffer.h"
#include "base/rect.h"
#include "text/draw_glyph.h"
#include "text/mask_gamma.h"
#include "text/rasterizer.h"

#include <climits>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// Drawing a glyph mask: exact bytes for light on dark and dark on light through the tables, the plain mix and its
// rounding, clipping at every edge, the damage recorded, pen positions past the int range, malformed masks.

namespace {

constexpr base::Pixel darkCanvas = base::rgb(0x12, 0x12, 0x12);
constexpr base::Pixel white = base::rgb(255, 255, 255);
constexpr base::Pixel black = base::rgb(0, 0, 0);

// Gamma 1 without contrast: every table is unchanged coverage, so the mix alone is tested.
const text::MaskGamma plainMix(1, 0);

text::GlyphMask filledMask(std::int32_t left, std::int32_t top, std::int32_t width, std::int32_t height,
                           std::uint8_t coverage) {
    return {.left = left,
            .top = top,
            .width = width,
            .height = height,
            .coverage = std::vector<std::uint8_t>(static_cast<std::size_t>(width * height), coverage)};
}

base::PixelBuffer canvas(int width, int height, base::Pixel color) {
    base::PixelBuffer buffer(width, height);
    buffer.fill(buffer.bounds(), color);
    buffer.takeDamage();
    return buffer;
}

// The buffer's pixels changed from color, as rows of '#' and '.'.
std::vector<std::string> changed(const base::PixelBuffer& buffer, base::Pixel color) {
    std::vector<std::string> rows;
    for (int y = 0; y < buffer.height(); ++y) {
        std::string row;
        for (base::Pixel pixel : buffer.row(y)) {
            row += pixel == color ? '.' : '#';
        }
        rows.push_back(row);
    }
    return rows;
}

bool drawThrows(const text::GlyphMask& mask) {
    base::PixelBuffer buffer(4, 4);
    try {
        text::drawGlyphMask(buffer, mask, 0, 0, white, plainMix.table(0));
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

} // namespace

// White text, half covered, on #121212: table 7 makes 128 into 188 (mask_gamma_test.cpp), and
// (255 × 188 + 18 × 67 + 127) / 255 = 193. Black on white: table 0 makes it 119, (255 × 136 + 127) / 255 = 136.
TEST(drawGlyphLightOnDarkAndDarkOnLight) {
    const text::MaskGamma chromeOnWindows(0, 1);
    base::PixelBuffer dark = canvas(1, 1, darkCanvas);
    text::drawGlyphMask(dark, filledMask(0, 0, 1, 1, 128), 0, 0, white, chromeOnWindows.tableFor(white));
    CHECK_EQUAL(dark.pixel(0, 0), base::rgb(193, 193, 193));

    base::PixelBuffer light = canvas(1, 1, white);
    text::drawGlyphMask(light, filledMask(0, 0, 1, 1, 128), 0, 0, black, chromeOnWindows.tableFor(black));
    CHECK_EQUAL(light.pixel(0, 0), base::rgb(136, 136, 136));
}

// Red at 51 of 255 over blue: 51 red (51.498 to the nearest), 204 blue (204.498). 1 at 128 of 255 is 0.502, so 1;
// at 127 0.498, so 0.
TEST(drawGlyphMixesEachChannelToTheNearest) {
    base::PixelBuffer buffer = canvas(1, 1, base::rgb(0, 0, 255));
    text::drawGlyphMask(buffer, filledMask(0, 0, 1, 1, 51), 0, 0, base::rgb(255, 0, 0), plainMix.table(0));
    CHECK_EQUAL(buffer.pixel(0, 0), base::rgb(51, 0, 204));

    base::PixelBuffer rounding = canvas(2, 1, black);
    text::GlyphMask mask = filledMask(0, 0, 2, 1, 128);
    mask.coverage[1] = 127;
    text::drawGlyphMask(rounding, mask, 0, 0, base::rgb(1, 1, 1), plainMix.table(0));
    CHECK_EQUAL(rounding.pixel(0, 0), base::rgb(1, 1, 1));
    CHECK_EQUAL(rounding.pixel(1, 0), black);
}

TEST(drawGlyphNoCoverageKeepsTheBackgroundFullGivesTheColour) {
    const text::MaskGamma chromeOnWindows(0, 1);
    base::PixelBuffer buffer = canvas(2, 1, darkCanvas);
    text::GlyphMask mask = filledMask(0, 0, 2, 1, 0);
    mask.coverage[1] = 255;
    const base::Pixel text = base::rgb(200, 100, 50);
    text::drawGlyphMask(buffer, mask, 0, 0, text, chromeOnWindows.tableFor(text));
    CHECK_EQUAL(buffer.pixel(0, 0), darkCanvas);
    CHECK_EQUAL(buffer.pixel(1, 0), text);
}

// The mask's left and top place it from the pen: a 2 × 2 mask at 1, −1 from a pen at 1, 2 covers 2..3 by 1..2.
TEST(drawGlyphPlacesTheMaskFromThePen) {
    base::PixelBuffer buffer = canvas(5, 4, black);
    text::drawGlyphMask(buffer, filledMask(1, -1, 2, 2, 255), 1, 2, white, plainMix.table(7));
    CHECK_EQUAL(changed(buffer, black), (std::vector<std::string>{".....", "..##.", "..##.", "....."}));
    CHECK((buffer.takeDamage() == std::vector<base::Rect>{base::Rect{.x = 2, .y = 1, .width = 2, .height = 2}}));
}

// A 3 × 3 mask hanging off each corner of a 4 × 4 buffer: only the part inside is drawn and damaged. Off the top
// left, only the mask's last column and its lower two rows are inside, so only they are covered: reading the mask
// from its first column would draw nothing.
TEST(drawGlyphClipsAtEveryEdge) {
    base::PixelBuffer topLeft = canvas(4, 4, black);
    text::GlyphMask lastColumn = filledMask(0, 0, 3, 3, 0);
    lastColumn.coverage[1 * 3 + 2] = 255;
    lastColumn.coverage[2 * 3 + 2] = 255;
    text::drawGlyphMask(topLeft, lastColumn, -2, -1, white, plainMix.table(7));
    CHECK_EQUAL(changed(topLeft, black), (std::vector<std::string>{"#...", "#...", "....", "...."}));
    CHECK((topLeft.takeDamage() == std::vector<base::Rect>{base::Rect{.x = 0, .y = 0, .width = 1, .height = 2}}));

    base::PixelBuffer bottomRight = canvas(4, 4, black);
    text::drawGlyphMask(bottomRight, filledMask(0, 0, 3, 3, 255), 2, 3, white, plainMix.table(7));
    CHECK_EQUAL(changed(bottomRight, black), (std::vector<std::string>{"....", "....", "....", "..##"}));
    CHECK((bottomRight.takeDamage() == std::vector<base::Rect>{base::Rect{.x = 2, .y = 3, .width = 2, .height = 1}}));
}

// Clipped to a rect as well: a 3 × 3 mask across a 2 × 2 clip changes and damages only the clip's pixels; a clip
// off the buffer, or empty, changes none.
TEST(drawGlyphClipsToARect) {
    base::PixelBuffer buffer = canvas(5, 5, black);
    const base::Rect clip{.x = 2, .y = 1, .width = 2, .height = 2};
    text::drawGlyphMask(buffer, filledMask(0, 0, 3, 3, 255), 1, 0, white, plainMix.table(7), clip);
    CHECK_EQUAL(changed(buffer, black), (std::vector<std::string>{".....", "..##.", "..##.", ".....", "....."}));
    CHECK((buffer.takeDamage() == std::vector<base::Rect>{clip}));
    base::PixelBuffer untouched = canvas(4, 4, black);
    const base::Rect offBuffer{.x = 4, .y = 0, .width = 3, .height = 3};
    text::drawGlyphMask(untouched, filledMask(0, 0, 9, 9, 255), 0, 0, white, plainMix.table(7), offBuffer);
    text::drawGlyphMask(untouched, filledMask(0, 0, 9, 9, 255), 0, 0, white, plainMix.table(7), base::Rect{});
    CHECK(untouched.takeDamage().empty());
}

TEST(drawGlyphWhollyOutsideDrawsAndDamagesNothing) {
    base::PixelBuffer buffer = canvas(4, 4, black);
    for (const auto& [x, y] : std::vector<std::pair<int, int>>{{-3, 0}, {4, 0}, {0, -3}, {0, 4}}) {
        text::drawGlyphMask(buffer, filledMask(0, 0, 3, 3, 255), x, y, white, plainMix.table(7));
    }
    text::drawGlyphMask(buffer, filledMask(0, 0, 0, 0, 255), 1, 1, white, plainMix.table(7));
    CHECK_EQUAL(changed(buffer, black), (std::vector<std::string>{"....", "....", "....", "...."}));
    CHECK(buffer.takeDamage().empty());
}

// A pen near the int range's ends plus the mask's offset must clip, not wrap around onto the buffer.
TEST(drawGlyphPenPastTheIntRangeClips) {
    base::PixelBuffer buffer = canvas(4, 4, black);
    text::drawGlyphMask(buffer, filledMask(10, 10, 3, 3, 255), INT_MAX, INT_MAX, white, plainMix.table(7));
    text::drawGlyphMask(buffer, filledMask(-10, -10, 3, 3, 255), INT_MIN, INT_MIN, white, plainMix.table(7));
    // INT_MAX twice wraps to −2 in 32 bits, which would land on the buffer, its rows on it too.
    text::drawGlyphMask(buffer, filledMask(INT_MAX, 0, 3, 3, 255), INT_MAX, 0, white, plainMix.table(7));
    CHECK(buffer.takeDamage().empty());
}

TEST(drawGlyphRefusesMalformedMasks) {
    text::GlyphMask cutShort = filledMask(0, 0, 2, 2, 255);
    cutShort.coverage.pop_back();
    CHECK(drawThrows(cutShort));
    CHECK(drawThrows({.left = 0, .top = 0, .width = -1, .height = -1, .coverage = {1}}));
    CHECK(!drawThrows(filledMask(0, 0, 2, 2, 255)));
}
