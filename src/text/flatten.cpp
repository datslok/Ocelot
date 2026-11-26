#include "text/flatten.h"

#include <cmath>
#include <cstdlib>
#include <optional>

namespace text {

namespace {

// A curve is drawn as one line once it bends at most this far: FreeType's ONE_PIXEL / 4, in the measure below.
constexpr std::int64_t flatEnoughBend = subpixelsPerPixel / 4;

std::optional<std::int32_t> toSubpixels(double value) {
    if (!std::isfinite(value) || std::abs(value) > static_cast<double>(maxRasterCoordinate)) {
        return std::nullopt;
    }
    return static_cast<std::int32_t>(std::llround(value));
}

// One multiply and one rounding, then the phase added as an integer, so no multiply and add can be fused into a
// different result: the same subpixels on every machine.
std::optional<RasterPoint> place(Point point, double subpixelsPerUnit, std::int32_t phase) {
    const auto x = toSubpixels(static_cast<double>(point.x) * subpixelsPerUnit);
    const auto y = toSubpixels(-static_cast<double>(point.y) * subpixelsPerUnit);
    if (!x || !y) {
        return std::nullopt;
    }
    const std::int64_t movedX = std::int64_t{*x} + phase;
    if (std::abs(movedX) > maxRasterCoordinate) {
        return std::nullopt;
    }
    return RasterPoint{.x = static_cast<std::int32_t>(movedX), .y = *y};
}

void lineTo(RasterPoint& current, RasterPoint to, std::vector<RasterLine>& lines) {
    if (to != current) {
        lines.push_back({.from = current, .to = to});
    }
    current = to;
}

// How far the curve bends from its chord, as FreeType measures it (gray_render_conic): |p0 - 2 p1 + p2|, the larger
// of x and y. The curve's farthest point is a quarter of this from the chord.
std::int64_t bendOf(RasterPoint start, RasterPoint control, RasterPoint end) {
    const std::int64_t x = std::int64_t{start.x} - 2 * std::int64_t{control.x} + end.x;
    const std::int64_t y = std::int64_t{start.y} - 2 * std::int64_t{control.y} + end.y;
    return std::max(std::abs(x), std::abs(y));
}

// Halving a curve quarters its bend, so 2^level pieces bend by bend / 4^level each. FreeType shifts the bend right
// by 2 each time, which floors it: a piece may then bend up to 1/4 px plus 3 subpixels. Comparing against
// flatEnoughBend * 4^level instead keeps every piece within 1/4 px, so each line within 1/16 px of its curve.
int levelFor(std::int64_t bend) {
    int level = 0;
    while (bend > (flatEnoughBend << (2 * level))) {
        ++level;
    }
    return level;
}

// The point at t = step / 2^level of B(t) = p0 + 2t (p1 - p0) + t^2 (p0 - 2 p1 + p2), from the formula rather than by
// forward differences, so no rounding builds up along the curve and the last point is the end exactly. Rounded to
// the nearest subpixel, halves up (the shift floors). In 64 bits: coordinates under 2^24 apart, step and 2^level at
// most 2^10 (the bend of coordinates under 2^23 needs at most 10 levels), so each product stays under 2^46.
std::int32_t pointOnCurve(std::int64_t start, std::int64_t control, std::int64_t end, std::int64_t step, int level) {
    const std::int64_t count = std::int64_t{1} << level;
    const std::int64_t sum = 2 * step * count * (control - start) + step * step * (start - 2 * control + end);
    const int shift = 2 * level;
    const std::int64_t half = shift == 0 ? 0 : std::int64_t{1} << (shift - 1);
    return static_cast<std::int32_t>(start + ((sum + half) >> shift));
}

void quadTo(RasterPoint& current, RasterPoint control, RasterPoint end, std::vector<RasterLine>& lines) {
    const RasterPoint start = current;
    const int level = levelFor(bendOf(start, control, end));
    const std::int64_t count = std::int64_t{1} << level;
    for (std::int64_t step = 1; step < count; ++step) {
        lineTo(current,
               {.x = pointOnCurve(start.x, control.x, end.x, step, level),
                .y = pointOnCurve(start.y, control.y, end.y, step, level)},
               lines);
    }
    lineTo(current, end, lines);
}

} // namespace

std::expected<void, RasterError> flatten(std::span<const PathSegment> segments, GlyphPlacement placement,
                                         std::vector<RasterLine>& lines) {
    lines.clear();
    const double subpixelsPerUnit = placement.pixelsPerUnit * subpixelsPerPixel;
    RasterPoint start;
    RasterPoint current;
    for (const PathSegment& segment : segments) {
        if (segment.kind == SegmentKind::Close) {
            lineTo(current, start, lines);
            continue;
        }
        const auto end = place(segment.end, subpixelsPerUnit, placement.x);
        const auto control = place(segment.control, subpixelsPerUnit, placement.x);
        if (!end || !control) {
            lines.clear();
            return std::unexpected(RasterError::PointOutOfRange);
        }
        if (segment.kind == SegmentKind::MoveTo) {
            lineTo(current, start, lines);
            start = *end;
            current = *end;
        } else if (segment.kind == SegmentKind::LineTo) {
            lineTo(current, *end, lines);
        } else {
            quadTo(current, *control, *end, lines);
        }
    }
    lineTo(current, start, lines);
    return {};
}

} // namespace text
