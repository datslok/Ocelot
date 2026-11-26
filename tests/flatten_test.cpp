#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/flatten.h"
#include "text/font.h"
#include "text/glyph_data.h"
#include "text/glyph_outline.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <string>
#include <vector>

// Flattening: placing points (scale, flip, phase), how many lines a curve becomes, how close they keep to it, closed
// contours, refused sizes; then every DejaVu Sans glyph at two sizes.

namespace {

// One font unit is one subpixel: the tests' curves are written in subpixels.
constexpr text::GlyphPlacement unitIsSubpixel = {.pixelsPerUnit = 1.0 / text::subpixelsPerPixel};

text::PathSegment moveTo(float x, float y) {
    return {.kind = text::SegmentKind::MoveTo, .end = {.x = x, .y = y}};
}

text::PathSegment lineTo(float x, float y) {
    return {.kind = text::SegmentKind::LineTo, .end = {.x = x, .y = y}};
}

text::PathSegment quadTo(float controlX, float controlY, float x, float y) {
    return {.kind = text::SegmentKind::QuadTo, .control = {.x = controlX, .y = controlY}, .end = {.x = x, .y = y}};
}

const text::PathSegment closePath = {.kind = text::SegmentKind::Close};

std::vector<text::RasterLine> flattened(const std::vector<text::PathSegment>& segments,
                                        text::GlyphPlacement placement = unitIsSubpixel) {
    std::vector<text::RasterLine> lines;
    const auto result = text::flatten(segments, placement, lines);
    if (!result) {
        test::recordFailure(__FILE__, __LINE__, "flatten refused the segments");
    }
    return lines;
}

std::string pointText(text::RasterPoint point) {
    return std::format("{},{}", point.x, point.y);
}

std::string linesText(const std::vector<text::RasterLine>& lines) {
    std::string text;
    for (const text::RasterLine& line : lines) {
        text += std::format("{}>{} ", pointText(line.from), pointText(line.to));
    }
    return text;
}

// The lines a quadratic from (0, 0) through (100, bendY / 2) to (200, 0) becomes, y up as fonts have it. Its bend,
// |p0 - 2 p1 + p2|, is bendY subpixels.
std::size_t linesForBend(float bendY) {
    return flattened({moveTo(0, 0), quadTo(100, bendY / 2, 200, 0), closePath}).size() - 1;
}

struct Quadratic {
    double x0, y0, x1, y1, x2, y2;
};

// The farthest the curve gets from the lines it became, in pixels: the curve sampled every 1/4096 of t, each sample
// against the piece its t falls in (pieces are equal steps of t), as the distance to that line.
double farthestFromLines(const Quadratic& curve, const std::vector<text::RasterLine>& pieces) {
    double farthest = 0;
    const int samples = 4096;
    for (int sample = 0; sample <= samples; ++sample) {
        const double t = static_cast<double>(sample) / samples;
        const double x = (1 - t) * (1 - t) * curve.x0 + 2 * t * (1 - t) * curve.x1 + t * t * curve.x2;
        const double y = (1 - t) * (1 - t) * curve.y0 + 2 * t * (1 - t) * curve.y1 + t * t * curve.y2;
        const auto index =
            std::min(pieces.size() - 1, static_cast<std::size_t>(t * static_cast<double>(pieces.size())));
        const text::RasterLine& line = pieces[index];
        const double ax = line.from.x, ay = line.from.y, bx = line.to.x, by = line.to.y;
        const double length = (bx - ax) * (bx - ax) + (by - ay) * (by - ay);
        const double along = std::clamp(((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / length, 0.0, 1.0);
        const double distance = std::hypot(x - (ax + along * (bx - ax)), y - (ay + along * (by - ay)));
        farthest = std::max(farthest, distance / text::subpixelsPerPixel);
    }
    return farthest;
}

// Every line starts where the one before ended, except where a contour begins, and then the one before has come back
// to its contour's start. The first broken spot, or nothing.
std::string firstOpenContour(const std::vector<text::RasterLine>& lines) {
    if (lines.empty()) {
        return {};
    }
    text::RasterPoint contourStart = lines.front().from;
    for (std::size_t index = 1; index < lines.size(); ++index) {
        if (lines[index].from == lines[index - 1].to) {
            continue;
        }
        if (lines[index - 1].to != contourStart) {
            return std::format("line {} ends at {}, its contour began at {}", index - 1, pointText(lines[index - 1].to),
                               pointText(contourStart));
        }
        contourStart = lines[index].from;
    }
    if (lines.back().to != contourStart) {
        return std::format("the last line ends at {}, its contour began at {}", pointText(lines.back().to),
                           pointText(contourStart));
    }
    return {};
}

} // namespace

// Font units scaled to subpixels, y turned down, the phase added after; 16 px DejaVu (2048 units) makes one unit
// 2 subpixels exactly.
TEST(flattenPlacesPoints) {
    const text::GlyphPlacement placement = {.pixelsPerUnit = 16.0 / 2048, .x = 64};
    const auto lines = flattened({moveTo(0, 0), lineTo(100, 50), lineTo(-7, 3), closePath}, placement);
    CHECK_EQUAL(linesText(lines), std::string("64,0>264,-100 264,-100>50,-6 50,-6>64,0 "));
}

// To the nearest subpixel: 0.5 font units at 1 subpixel each lands on 1 (halves away from zero), 0.25 on 0.
TEST(flattenRoundsToSubpixels) {
    const auto lines = flattened({moveTo(0, 0), lineTo(0.5f, 0.25f), lineTo(-0.5f, -2.75f), closePath});
    CHECK_EQUAL(linesText(lines), std::string("0,0>1,0 1,0>-1,3 -1,3>0,0 "));
}

// A line of no length is left out; a contour is closed by Close, by the next MoveTo, or by the end.
TEST(flattenClosesEveryContour) {
    const auto lines = flattened(
        {moveTo(0, 0), lineTo(0, 0), lineTo(10, 0), lineTo(10, -10), moveTo(20, 0), lineTo(30, 0), lineTo(30, -10)});
    CHECK_EQUAL(linesText(lines), std::string("0,0>10,0 10,0>10,10 10,10>0,0 20,0>30,0 30,0>30,10 30,10>20,0 "));
}

// FreeType's rule: one line while the bend is at most 1/4 px (64 subpixels), the pieces doubling each time the bend
// passes 64 times another 4.
TEST(flattenLinesForEachBend) {
    CHECK_EQUAL(linesForBend(0), 1u);
    CHECK_EQUAL(linesForBend(64), 1u);
    CHECK_EQUAL(linesForBend(66), 2u);
    CHECK_EQUAL(linesForBend(256), 2u);
    CHECK_EQUAL(linesForBend(258), 4u);
    CHECK_EQUAL(linesForBend(1024), 4u);
    CHECK_EQUAL(linesForBend(1026), 8u);
}

// Each point lies on the curve, rounded: the quadratic (0, 0), (100, 600), (200, 0) at t = 1/8 is (25, 131.25).
TEST(flattenPointsLieOnTheCurve) {
    const auto lines = flattened({moveTo(0, 0), quadTo(100, 600, 200, 0), closePath});
    REQUIRE_EQUAL(lines.size(), 9u);
    CHECK_EQUAL(pointText(lines[0].to), std::string("25,-131"));
    CHECK_EQUAL(pointText(lines[3].to), std::string("100,-300"));
    CHECK_EQUAL(pointText(lines[7].to), std::string("200,0"));
}

// Every line within 1/16 px of its curve in x and in y, plus a subpixel for rounding (the curve's points as placed,
// then each point on it); the square root of 2 times that as a distance. On curves of every size and direction.
TEST(flattenKeepsCloseToTheCurve) {
    const std::vector<Quadratic> curves = {
        {0, 0, 100, 600, 200, 0},     {0, 0, 1000, 0, 1000, 1000},     {-300, 50, 7000, -9000, 12000, 3},
        {5, 5, 6, 90, 400, 7},        {0, 0, 64000, 64000, 128000, 0}, {0, 0, 1, 100, 2, 0},
        {0, 0, 0.5, 0.5, 300, 299.5},
    };
    for (const Quadratic& curve : curves) {
        const auto lines = flattened({moveTo(static_cast<float>(curve.x0), static_cast<float>(curve.y0)),
                                      quadTo(static_cast<float>(curve.x1), static_cast<float>(curve.y1),
                                             static_cast<float>(curve.x2), static_cast<float>(curve.y2))});
        // The flattened curve without the closing line; y turned down as flatten turns it.
        const std::vector<text::RasterLine> pieces(lines.begin(), lines.end() - 1);
        const Quadratic down = {curve.x0, -curve.y0, curve.x1, -curve.y1, curve.x2, -curve.y2};
        CHECK(farthestFromLines(down, pieces) <= std::sqrt(2.0) * (1.0 / 16 + 1.0 / text::subpixelsPerPixel));
    }
}

// A size whose points pass 2^23 subpixels either way, or that is not a number, is refused and leaves no lines.
TEST(flattenRefusesSizesTooLarge) {
    const float limit = static_cast<float>(text::maxRasterCoordinate);
    std::vector<text::RasterLine> lines = {{}};
    CHECK(text::flatten(std::vector{moveTo(0, 0), lineTo(limit, -limit)}, unitIsSubpixel, lines).has_value());
    const auto past = text::flatten(std::vector{moveTo(0, 0), lineTo(10, 0), lineTo(10, 10), lineTo(limit + 1, 0)},
                                    unitIsSubpixel, lines);
    REQUIRE(!past.has_value());
    CHECK(past.error() == text::RasterError::PointOutOfRange);
    CHECK(lines.empty());
    lines = {{}};
    CHECK(!text::flatten(std::vector{moveTo(0, 0), lineTo(0, -limit - 1)}, unitIsSubpixel, lines).has_value());
    CHECK(lines.empty());
    const text::GlyphPlacement pastByPhase = {.pixelsPerUnit = unitIsSubpixel.pixelsPerUnit, .x = 1};
    CHECK(!text::flatten(std::vector{moveTo(limit, 0)}, pastByPhase, lines).has_value());
    const text::GlyphPlacement notANumber = {.pixelsPerUnit = std::numeric_limits<double>::quiet_NaN()};
    CHECK(!text::flatten(std::vector{moveTo(1, 0)}, notANumber, lines).has_value());
    const text::GlyphPlacement infinite = {.pixelsPerUnit = std::numeric_limits<double>::infinity()};
    CHECK(!text::flatten(std::vector{moveTo(1, 0)}, infinite, lines).has_value());
}

// Every glyph of DejaVu Sans at 16 and 200 px: flattened, every contour closed.
TEST(flattenEveryDejaVuGlyph) {
    const std::vector<std::uint8_t> bytes = test::readFontBytes(test::dejaVuSans);
    const auto font = text::openFont(base::ByteView(bytes));
    REQUIRE(font.has_value());
    const auto data = text::GlyphData::read(*font);
    REQUIRE(data.has_value());
    text::GlyphOutline outline;
    std::vector<text::PathSegment> segments;
    std::vector<text::RasterLine> lines;
    int failed = 0;
    std::string first;
    for (double pixels : {16.0, 200.0}) {
        const text::GlyphPlacement placement = {.pixelsPerUnit = pixels / font->head.unitsPerEm, .x = 128};
        for (std::uint16_t glyph = 0; glyph < data->numGlyphs(); ++glyph) {
            REQUIRE(data->outline(glyph, outline).has_value());
            segments.clear();
            text::appendSegments(outline, segments);
            const auto result = text::flatten(segments, placement, lines);
            const std::string problem = result ? firstOpenContour(lines) : std::string("refused");
            if (!problem.empty() && failed++ == 0) {
                first = std::format("glyph {} at {} px: {}", glyph, pixels, problem);
            }
        }
    }
    CHECK_EQUAL(failed, 0);
    CHECK_EQUAL(first, std::string());
}
