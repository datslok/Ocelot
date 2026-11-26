#include "text/glyph_outline.h"

#include <algorithm>
#include <span>

namespace text {

namespace {

Point positionOf(const OutlinePoint& point) {
    return {.x = point.x, .y = point.y};
}

Point midpoint(const OutlinePoint& first, const OutlinePoint& second) {
    return {.x = (first.x + second.x) * 0.5f, .y = (first.y + second.y) * 0.5f};
}

void quadTo(const OutlinePoint& control, Point end, std::vector<PathSegment>& segments) {
    segments.push_back({.kind = SegmentKind::QuadTo, .control = positionOf(control), .end = end});
}

// No on-curve point at all: it starts midway between the last point and the first, and every curve ends midway to
// the next, the last back at the start.
void appendOffCurveContour(std::span<const OutlinePoint> contour, std::vector<PathSegment>& segments) {
    const Point start = midpoint(contour.back(), contour.front());
    segments.push_back({.kind = SegmentKind::MoveTo, .end = start});
    for (std::size_t index = 0; index < contour.size(); ++index) {
        const bool last = index + 1 == contour.size();
        quadTo(contour[index], last ? start : midpoint(contour[index], contour[index + 1]), segments);
    }
    segments.push_back({.kind = SegmentKind::Close});
}

// From the first on-curve point round to it again: an on-curve point after another is a line (except the last, back
// at the start, left to Close), after an off-curve point the end of its curve; an off-curve point after another ends
// the other's curve midway between them.
void appendContour(std::span<const OutlinePoint> contour, std::vector<PathSegment>& segments) {
    const auto firstOnCurve = std::ranges::find_if(contour, &OutlinePoint::onCurve);
    if (firstOnCurve == contour.end()) {
        appendOffCurveContour(contour, segments);
        return;
    }
    const auto start = static_cast<std::size_t>(firstOnCurve - contour.begin());
    segments.push_back({.kind = SegmentKind::MoveTo, .end = positionOf(*firstOnCurve)});
    const OutlinePoint* control = nullptr;
    for (std::size_t step = 1; step <= contour.size(); ++step) {
        const OutlinePoint& point = contour[(start + step) % contour.size()];
        if (!point.onCurve) {
            if (control != nullptr) {
                quadTo(*control, midpoint(*control, point), segments);
            }
            control = &point;
        } else if (control != nullptr) {
            quadTo(*control, positionOf(point), segments);
            control = nullptr;
        } else if (step < contour.size()) {
            segments.push_back({.kind = SegmentKind::LineTo, .end = positionOf(point)});
        }
    }
    segments.push_back({.kind = SegmentKind::Close});
}

} // namespace

void appendSegments(const GlyphOutline& outline, std::vector<PathSegment>& segments) {
    std::size_t first = 0;
    for (std::uint32_t last : outline.contourEnds) {
        appendContour(std::span(outline.points).subspan(first, last + 1 - first), segments);
        first = last + 1;
    }
}

} // namespace text
