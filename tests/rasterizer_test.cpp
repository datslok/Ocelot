#include "exact_coverage.h"
#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/character_map.h"
#include "text/flatten.h"
#include "text/font.h"
#include "text/glyph_data.h"
#include "text/glyph_outline.h"
#include "text/rasterizer.h"

#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <vector>

// Coverage: exact bytes for shapes worked out by hand (fractions of pixels, holes, windings, bands, the box), then
// glyphs of Ahem and DejaVu Sans against an oracle that clips each contour against each pixel; limits and lines a
// page could send.

namespace {

constexpr std::int32_t pixel = text::subpixelsPerPixel;

// A rectangle in subpixels, clockwise on the screen (y down) unless reversed.
std::vector<text::RasterLine> rectangle(std::int32_t left, std::int32_t top, std::int32_t right, std::int32_t bottom,
                                        bool reversed = false) {
    const text::RasterPoint a = {.x = left, .y = top};
    const text::RasterPoint b = {.x = right, .y = top};
    const text::RasterPoint c = {.x = right, .y = bottom};
    const text::RasterPoint d = {.x = left, .y = bottom};
    if (reversed) {
        return {{a, d}, {d, c}, {c, b}, {b, a}};
    }
    return {{a, b}, {b, c}, {c, d}, {d, a}};
}

std::vector<text::RasterLine> joined(std::vector<text::RasterLine> first, const std::vector<text::RasterLine>& second) {
    first.insert(first.end(), second.begin(), second.end());
    return first;
}

text::GlyphMask filled(const std::vector<text::RasterLine>& lines) {
    text::Rasterizer rasterizer;
    text::GlyphMask mask;
    if (!rasterizer.fill(lines, mask)) {
        test::recordFailure(__FILE__, __LINE__, "fill refused the lines");
    }
    return mask;
}

// The mask as text: its place and size, then its rows of bytes.
std::string maskText(const text::GlyphMask& mask) {
    std::string text = std::format("at {},{} size {}x{}:", mask.left, mask.top, mask.width, mask.height);
    for (std::int32_t y = 0; y < mask.height; ++y) {
        text += " |";
        for (std::int32_t x = 0; x < mask.width; ++x) {
            text += std::format(" {}", mask.coverage[static_cast<std::size_t>(y * mask.width + x)]);
        }
    }
    return text;
}

// How far the rasterizer's mask is from the oracle's: the same box, no pixel more than one level off. The first
// pixel further off, or nothing.
std::string compareWithOracle(const std::vector<text::RasterLine>& lines, std::string_view name) {
    const text::GlyphMask actual = filled(lines);
    const text::GlyphMask expected = test::exactCoverage(lines);
    if (actual.left != expected.left || actual.top != expected.top || actual.width != expected.width ||
        actual.height != expected.height) {
        return std::format("{}: box {},{} {}x{}, the oracle's {},{} {}x{}", name, actual.left, actual.top, actual.width,
                           actual.height, expected.left, expected.top, expected.width, expected.height);
    }
    for (std::size_t index = 0; index < actual.coverage.size(); ++index) {
        const int difference = actual.coverage[index] - expected.coverage[index];
        if (std::abs(difference) > 1) {
            return std::format("{}: pixel {},{} is {}, the oracle's {}", name, index % actual.width,
                               index / actual.width, actual.coverage[index], expected.coverage[index]);
        }
    }
    return {};
}

// A test font's glyphs as lines at a size and phase.
class GlyphLines {
public:
    explicit GlyphLines(const test::TestFont& testFont) : bytes(test::readFontBytes(testFont)) {}

    std::vector<text::RasterLine> of(char32_t character, double pixels, std::int32_t phase) {
        const auto font = text::openFont(base::ByteView(bytes));
        const auto map = text::readCharacterMap(*font);
        const auto data = text::GlyphData::read(*font);
        text::GlyphOutline outline;
        if (!data->outline(map->glyphFor(character), outline)) {
            test::recordFailure(__FILE__, __LINE__, "glyph refused");
        }
        std::vector<text::PathSegment> segments;
        text::appendSegments(outline, segments);
        std::vector<text::RasterLine> lines;
        const text::GlyphPlacement placement = {.pixelsPerUnit = pixels / font->head.unitsPerEm, .x = phase};
        if (!text::flatten(segments, placement, lines)) {
            test::recordFailure(__FILE__, __LINE__, "flatten refused the glyph");
        }
        return lines;
    }

private:
    std::vector<std::uint8_t> bytes;
};

// Each character at each size and phase against the oracle; the first difference, or nothing.
std::string firstDifference(std::u32string_view characters, const std::vector<double>& sizes,
                            const std::vector<std::int32_t>& phases) {
    GlyphLines dejaVu(test::dejaVuSans);
    for (char32_t character : characters) {
        for (double size : sizes) {
            for (std::int32_t phase : phases) {
                const std::string name =
                    std::format("U+{:04X} at {} px, phase {}", static_cast<std::uint32_t>(character), size, phase);
                const std::string difference = compareWithOracle(dejaVu.of(character, size, phase), name);
                if (!difference.empty()) {
                    return difference;
                }
            }
        }
    }
    return {};
}

} // namespace

// From 1/4 to 2 px across, one row: three quarters of the first pixel (191.25 to the nearest, 191), all of the next.
TEST(rasterizerFractionsOfAPixel) {
    CHECK_EQUAL(maskText(filled(rectangle(pixel / 4, 0, 2 * pixel, pixel))), std::string("at 0,0 size 2x1: | 191 255"));
    // Half of each pixel's width, three quarters of its height: 0.375 of 255 is 95.6, so 96.
    CHECK_EQUAL(maskText(filled(rectangle(pixel / 2, pixel / 4, 3 * pixel / 2, pixel))),
                std::string("at 0,0 size 2x1: | 96 96"));
}

// A triangle over half a pixel: 127.5, halves up to 128.
TEST(rasterizerHalfAPixel) {
    const text::RasterPoint a = {.x = 0, .y = 0};
    const text::RasterPoint b = {.x = pixel, .y = pixel};
    const text::RasterPoint c = {.x = 0, .y = pixel};
    CHECK_EQUAL(maskText(filled({{a, b}, {b, c}, {c, a}})), std::string("at 0,0 size 1x1: | 128"));
}

// The box is the lines' extent rounded outward, wherever it lies: here left of and above the pen, a quarter of each
// of four pixels.
TEST(rasterizerBoxAroundTheLines) {
    CHECK_EQUAL(maskText(filled(rectangle(-3 * pixel / 2, -pixel / 2, -pixel / 2, pixel / 2))),
                std::string("at -2,-1 size 2x2: | 64 64 | 64 64"));
}

// Non-zero: a contour wound the other way inside cuts a hole; wound the same way it covers twice, still full.
// Which way the shape winds does not matter.
TEST(rasterizerNonZeroRule) {
    const auto outer = rectangle(0, 0, 3 * pixel, 3 * pixel);
    const std::string hole = "at 0,0 size 3x3: | 255 255 255 | 255 0 255 | 255 255 255";
    const std::string full = "at 0,0 size 3x3: | 255 255 255 | 255 255 255 | 255 255 255";
    CHECK_EQUAL(maskText(filled(joined(outer, rectangle(pixel, pixel, 2 * pixel, 2 * pixel, true)))), hole);
    CHECK_EQUAL(maskText(filled(joined(outer, rectangle(pixel, pixel, 2 * pixel, 2 * pixel)))), full);
    CHECK_EQUAL(maskText(filled(joined(rectangle(0, 0, 3 * pixel, 3 * pixel, true),
                                       rectangle(pixel, pixel, 2 * pixel, 2 * pixel)))),
                hole);
}

// 131 rows, three bands of 64: half of each pixel's width, the first and last rows three quarters of their height,
// the same in every band.
TEST(rasterizerAcrossBands) {
    const text::GlyphMask mask = filled(rectangle(pixel / 2, pixel / 4, 3 * pixel / 2, 130 * pixel + 3 * pixel / 4));
    REQUIRE_EQUAL(mask.height, 131);
    REQUIRE_EQUAL(mask.width, 2);
    std::string wrong;
    for (std::int32_t row = 0; row < mask.height; ++row) {
        const int expected = row == 0 || row == 130 ? 96 : 128;
        for (std::int32_t x = 0; x < 2; ++x) {
            if (mask.coverage[static_cast<std::size_t>(row * 2 + x)] != expected && wrong.empty()) {
                wrong = std::format("row {} pixel {}", row, x);
            }
        }
    }
    CHECK_EQUAL(wrong, std::string());
    // A slanted edge crossing every band boundary, against the oracle.
    const text::RasterPoint a = {.x = 0, .y = 0};
    const text::RasterPoint b = {.x = 3 * pixel + 77, .y = 200 * pixel + 5};
    const text::RasterPoint c = {.x = 0, .y = 200 * pixel + 5};
    CHECK_EQUAL(compareWithOracle({{a, b}, {b, c}, {c, a}}, "slanted"), std::string());
}

// Ahem's X is its em square, 800 units up and 200 down of 1000: at 10 px, a quarter pixel right, a quarter of the
// first column's width uncovered and a quarter of the last's covered; every row full.
TEST(rasterizerAhemSquare) {
    GlyphLines ahem(test::ahem);
    const text::GlyphMask mask = filled(ahem.of(U'X', 10, pixel / 4));
    REQUIRE_EQUAL(mask.width, 11);
    REQUIRE_EQUAL(mask.height, 10);
    CHECK_EQUAL(mask.left, 0);
    CHECK_EQUAL(mask.top, -8);
    std::string row;
    for (std::int32_t x = 0; x < mask.width; ++x) {
        row += std::format(" {}", mask.coverage[static_cast<std::size_t>(5 * mask.width + x)]);
    }
    CHECK_EQUAL(row, std::string(" 191 255 255 255 255 255 255 255 255 255 64"));
}

// DejaVu Sans' Latin letters and digits at text sizes, every phase.
TEST(rasterizerDejaVuAgainstTheOracle) {
    CHECK_EQUAL(
        firstDifference(U"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", {9, 16}, {0, 64, 128, 192}),
        std::string());
    CHECK_EQUAL(firstDifference(U"aegsQR&@%", {33.3}, {96}), std::string());
}

// Large: two bands and more, curves of many lines.
TEST(rasterizerDejaVuLargeAgainstTheOracle) {
    CHECK_EQUAL(firstDifference(U"g@&", {100}, {64}), std::string());
}

// No lines is an empty mask; a box wider or taller than maxMaskSide is refused, leaving the mask empty.
TEST(rasterizerLimits) {
    CHECK_EQUAL(maskText(filled({})), std::string("at 0,0 size 0x0:"));
    const std::int32_t side = text::maxMaskSide * pixel;
    CHECK_EQUAL(filled(rectangle(0, 0, side, pixel)).width, text::maxMaskSide);
    text::Rasterizer rasterizer;
    text::GlyphMask mask = filled(rectangle(0, 0, pixel, pixel));
    const auto wide = rasterizer.fill(rectangle(0, 0, side + 1, pixel), mask);
    REQUIRE(!wide.has_value());
    CHECK(wide.error() == text::RasterError::GlyphTooLarge);
    CHECK_EQUAL(maskText(mask), std::string("at 0,0 size 0x0:"));
    CHECK(mask.coverage.empty());
    CHECK(!rasterizer.fill(rectangle(0, -1, pixel, side), mask).has_value());
}

// Lines no glyph would make: random and unclosed, or one rectangle 100000 times over; a mask of the box, never a
// crash or a wrapped sum.
TEST(rasterizerHostileLines) {
    std::uint32_t state = 12345;
    const auto next = [&state] {
        state = state * 1664525 + 1013904223;
        return static_cast<std::int32_t>(state >> 8) % (100 * pixel) - 50 * pixel;
    };
    std::vector<text::RasterLine> lines;
    for (int index = 0; index < 2000; ++index) {
        lines.push_back({.from = {.x = next(), .y = next()}, .to = {.x = next(), .y = next()}});
    }
    text::Rasterizer rasterizer;
    text::GlyphMask mask;
    REQUIRE(rasterizer.fill(lines, mask).has_value());
    CHECK(mask.width <= 100 && mask.height <= 100);
    CHECK_EQUAL(mask.coverage.size(), static_cast<std::size_t>(mask.width * mask.height));
    lines.clear();
    const auto square = rectangle(0, 0, 2 * pixel, 2 * pixel);
    for (int copy = 0; copy < 100000; ++copy) {
        lines.insert(lines.end(), square.begin(), square.end());
    }
    CHECK_EQUAL(maskText(filled(lines)), std::string("at 0,0 size 2x2: | 255 255 | 255 255"));
}
