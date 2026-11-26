#include "glyph_paths.h"
#include "test.h"

#include "text/glyph_outline.h"

#include <cstdint>
#include <string>
#include <vector>

// Outlines to segments: where a contour starts, the implied on-curve points, the line left to Close; written as
// fontTools' paths are, so the dumps' paths check real glyphs the same way (tests/glyph_data_test.cpp).

namespace {

// One contour per list, each point x, y and on (true) or off the curve.
text::GlyphOutline outlineOf(const std::vector<std::vector<text::OutlinePoint>>& contours) {
    text::GlyphOutline outline;
    for (const auto& contour : contours) {
        outline.points.insert(outline.points.end(), contour.begin(), contour.end());
        outline.contourEnds.push_back(static_cast<std::uint32_t>(outline.points.size() - 1));
    }
    return outline;
}

std::string pathOf(const std::vector<std::vector<text::OutlinePoint>>& contours) {
    return test::pathText(outlineOf(contours));
}

} // namespace

TEST(segmentsOfNothing) {
    CHECK_EQUAL(pathOf({}), "");
}

// The closing line, back to the start, is left to Z.
TEST(segmentsOfLines) {
    CHECK_EQUAL(pathOf({{{10, 0, true}, {510, 0, true}, {510, 700, true}}}), "M 10 0 L 510 0 L 510 700 Z");
}

// Two off-curve points in a row: the on-curve point midway between them made explicit.
TEST(segmentsImpliedPoint) {
    CHECK_EQUAL(pathOf({{{0, 0, true}, {100, 200, false}, {300, 200, false}, {400, 0, true}}}),
                "M 0 0 Q 100 200 200 200 Q 300 200 400 0 Z");
}

// A contour starting off the curve starts at its first on-curve point, and its last curve ends there explicitly:
// only a closing line is left to Z.
TEST(segmentsStartOffCurve) {
    CHECK_EQUAL(pathOf({{{0, 0, false}, {10, 0, true}, {10, 10, false}, {0, 10, true}}}),
                "M 10 0 Q 10 10 0 10 Q 0 0 10 0 Z");
}

// Only off-curve points: the start is midway between the last and the first, here on half units.
TEST(segmentsOffCurveOnly) {
    CHECK_EQUAL(pathOf({{{0, 0, false}, {10, 0, false}, {10, 11, false}, {0, 11, false}}}),
                "M 0 5.5 Q 0 0 5 0 Q 10 0 10 5.5 Q 10 11 5 11 Q 0 11 0 5.5 Z");
}

// A contour of one point is a move and a close; contours follow one another.
TEST(segmentsSeveralContours) {
    CHECK_EQUAL(pathOf({{{5, 5, true}}, {{0, 0, true}, {1, 0, true}}}), "M 5 5 Z M 0 0 L 1 0 Z");
}

// The last point back on the start is a line drawn, not left to Z: only the point equal to the move is dropped by
// position in the contour, not by value.
TEST(segmentsLastPointOnStart) {
    CHECK_EQUAL(pathOf({{{0, 0, true}, {10, 0, true}, {0, 0, true}}}), "M 0 0 L 10 0 L 0 0 Z");
}

// Appending keeps what the vector held.
TEST(segmentsAppend) {
    std::vector<text::PathSegment> segments(1);
    text::appendSegments(outlineOf({{{1, 2, true}}}), segments);
    CHECK_EQUAL(segments.size(), 3u);
    CHECK(segments[1].kind == text::SegmentKind::MoveTo);
    CHECK_EQUAL(segments[1].end.x, 1.0f);
    CHECK(segments[2].kind == text::SegmentKind::Close);
}
