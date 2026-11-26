#include "exact_coverage.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <vector>

namespace test {

namespace {

struct Vertex {
    double x = 0;
    double y = 0;
};

using Polygon = std::vector<Vertex>;

struct Contour {
    Polygon vertices;
    double minX = std::numeric_limits<double>::max();
    double minY = std::numeric_limits<double>::max();
    double maxX = std::numeric_limits<double>::lowest();
    double maxY = std::numeric_limits<double>::lowest();
};

// In pixels: each contour's corners, with its bounds, as nothing of a contour reaches outside them.
std::vector<Contour> contoursOf(std::span<const text::RasterLine> lines) {
    std::vector<Contour> contours;
    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (index == 0 || lines[index].from != lines[index - 1].to) {
            contours.emplace_back();
        }
        Contour& contour = contours.back();
        const Vertex vertex = {.x = static_cast<double>(lines[index].from.x) / text::subpixelsPerPixel,
                               .y = static_cast<double>(lines[index].from.y) / text::subpixelsPerPixel};
        contour.vertices.push_back(vertex);
        contour.minX = std::min(contour.minX, vertex.x);
        contour.minY = std::min(contour.minY, vertex.y);
        contour.maxX = std::max(contour.maxX, vertex.x);
        contour.maxY = std::max(contour.maxY, vertex.y);
    }
    return contours;
}

// The part of the polygon on the side of one line where inside holds, as Sutherland and Hodgman clip: each edge kept,
// cut where it crosses, or dropped.
Polygon clip(const Polygon& polygon, const std::function<double(Vertex)>& inside) {
    Polygon kept;
    for (std::size_t index = 0; index < polygon.size(); ++index) {
        const Vertex from = polygon[index];
        const Vertex to = polygon[(index + 1) % polygon.size()];
        const double fromSide = inside(from);
        const double toSide = inside(to);
        if (fromSide >= 0) {
            kept.push_back(from);
        }
        if ((fromSide >= 0) != (toSide >= 0)) {
            const double along = fromSide / (fromSide - toSide);
            kept.push_back({.x = from.x + along * (to.x - from.x), .y = from.y + along * (to.y - from.y)});
        }
    }
    return kept;
}

double signedArea(const Polygon& polygon) {
    double twice = 0;
    for (std::size_t index = 0; index < polygon.size(); ++index) {
        const Vertex a = polygon[index];
        const Vertex b = polygon[(index + 1) % polygon.size()];
        twice += a.x * b.y - b.x * a.y;
    }
    return twice / 2;
}

double coverageOf(const std::vector<Contour>& contours, double left, double top) {
    double area = 0;
    for (const Contour& contour : contours) {
        if (contour.maxX <= left || contour.minX >= left + 1 || contour.maxY <= top || contour.minY >= top + 1) {
            continue;
        }
        Polygon part = clip(contour.vertices, [left](Vertex v) { return v.x - left; });
        part = clip(part, [left](Vertex v) { return left + 1 - v.x; });
        part = clip(part, [top](Vertex v) { return v.y - top; });
        part = clip(part, [top](Vertex v) { return top + 1 - v.y; });
        area += signedArea(part);
    }
    return std::min(std::abs(area), 1.0);
}

} // namespace

text::GlyphMask exactCoverage(std::span<const text::RasterLine> lines) {
    text::GlyphMask mask;
    if (lines.empty()) {
        return mask;
    }
    const std::vector<Contour> contours = contoursOf(lines);
    double minX = std::numeric_limits<double>::max();
    double minY = minX;
    double maxX = std::numeric_limits<double>::lowest();
    double maxY = maxX;
    for (const text::RasterLine& line : lines) {
        for (const text::RasterPoint point : {line.from, line.to}) {
            minX = std::min(minX, static_cast<double>(point.x) / text::subpixelsPerPixel);
            minY = std::min(minY, static_cast<double>(point.y) / text::subpixelsPerPixel);
            maxX = std::max(maxX, static_cast<double>(point.x) / text::subpixelsPerPixel);
            maxY = std::max(maxY, static_cast<double>(point.y) / text::subpixelsPerPixel);
        }
    }
    mask.left = static_cast<std::int32_t>(std::floor(minX));
    mask.top = static_cast<std::int32_t>(std::floor(minY));
    mask.width = static_cast<std::int32_t>(std::ceil(maxX)) - mask.left;
    mask.height = static_cast<std::int32_t>(std::ceil(maxY)) - mask.top;
    mask.coverage.resize(static_cast<std::size_t>(mask.width) * static_cast<std::size_t>(mask.height));
    for (std::int32_t y = 0; y < mask.height; ++y) {
        for (std::int32_t x = 0; x < mask.width; ++x) {
            const double covered = coverageOf(contours, mask.left + x, mask.top + y);
            mask.coverage[static_cast<std::size_t>(y * mask.width + x)] =
                static_cast<std::uint8_t>(std::floor(covered * 255 + 0.5));
        }
    }
    return mask;
}

} // namespace test
