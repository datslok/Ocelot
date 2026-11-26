#pragma once

#include <cstdint>
#include <vector>

namespace text {

// A position in font units, y up, as the font has it.
struct Point {
    float x = 0;
    float y = 0;
};

struct OutlinePoint {
    float x = 0;
    float y = 0;
    // Off-curve points are the control points of quadratic curves.
    bool onCurve = false;
};

// A glyph's TrueType outline with every component flattened in: its points, contour after contour. Kept and refilled
// by the caller, so reading a glyph allocates nothing once the vectors have grown.
struct GlyphOutline {
    std::vector<OutlinePoint> points;
    // The index of each contour's last point, ascending.
    std::vector<std::uint32_t> contourEnds;

    void clear() {
        points.clear();
        contourEnds.clear();
    }
};

enum class SegmentKind {
    MoveTo,
    LineTo,
    // A quadratic curve: control, then end.
    QuadTo,
    // A line back to the contour's start, if it is not there already.
    Close,
};

struct PathSegment {
    SegmentKind kind = SegmentKind::MoveTo;
    // QuadTo only.
    Point control = {};
    // Not for Close.
    Point end = {};
};

// The outline's contours as segments, appended: a contour starts at its first on-curve point (one of only off-curve
// points, midway between its last and first); two off-curve points in a row have an on-curve point midway between
// them (TrueType Fundamentals, https://learn.microsoft.com/en-us/typography/opentype/spec/ttch01); the line back to
// the start is left to Close. As fontTools draws contours, so its drawings check ours.
void appendSegments(const GlyphOutline& outline, std::vector<PathSegment>& segments);

} // namespace text
