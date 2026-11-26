#include "text/rasterizer.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

namespace text {

namespace {

constexpr std::int64_t subpixels = subpixelsPerPixel;

// Rows summed at once: text under 64 px is one band; larger glyphs keep at most 64 rows of sums.
constexpr std::int64_t bandRows = 64;

// What cells hold for a pixel fully covered: twice its area in subpixels, so a trapezoid's area stays whole
// (FreeType's cover × 2 × ONE_PIXEL).
constexpr std::int64_t fullPixel = 2 * subpixels * subpixels;

std::int64_t floorDivide(std::int64_t dividend, std::int64_t divisor) {
    if (divisor < 0) {
        dividend = -dividend;
        divisor = -divisor;
    }
    const std::int64_t quotient = dividend / divisor;
    return dividend % divisor != 0 && dividend < 0 ? quotient - 1 : quotient;
}

std::int64_t ceilDivide(std::int64_t dividend, std::int64_t divisor) {
    return -floorDivide(-dividend, divisor);
}

// To the nearest whole, halves up, whatever the signs.
std::int64_t roundedDivide(std::int64_t dividend, std::int64_t divisor) {
    if (divisor < 0) {
        dividend = -dividend;
        divisor = -divisor;
    }
    return floorDivide(2 * dividend + divisor, 2 * divisor);
}

// The lines' extent rounded outward to whole pixels.
struct PixelBox {
    std::int64_t left = 0;
    std::int64_t top = 0;
    std::int64_t right = 0;
    std::int64_t bottom = 0;
};

PixelBox boxOf(std::span<const RasterLine> lines) {
    std::int64_t minX = std::numeric_limits<std::int64_t>::max();
    std::int64_t minY = minX;
    std::int64_t maxX = std::numeric_limits<std::int64_t>::min();
    std::int64_t maxY = maxX;
    for (const RasterLine& line : lines) {
        minX = std::min({minX, std::int64_t{line.from.x}, std::int64_t{line.to.x}});
        minY = std::min({minY, std::int64_t{line.from.y}, std::int64_t{line.to.y}});
        maxX = std::max({maxX, std::int64_t{line.from.x}, std::int64_t{line.to.x}});
        maxY = std::max({maxY, std::int64_t{line.from.y}, std::int64_t{line.to.y}});
    }
    return {.left = floorDivide(minX, subpixels),
            .top = floorDivide(minY, subpixels),
            .right = ceilDivide(maxX, subpixels),
            .bottom = ceilDivide(maxY, subpixels)};
}

// A line in the box's subpixels, its top end first; direction is +1 when it was drawn downward, -1 upward.
struct Edge {
    std::int64_t topX = 0;
    std::int64_t topY = 0;
    std::int64_t bottomX = 0;
    std::int64_t bottomY = 0;
    std::int64_t direction = 0;

    // Rounded to a subpixel, from the line's own ends wherever it is asked, so pieces of the edge in neighbouring
    // rows and bands meet at the same point and each row's changes still add up to its cover.
    std::int64_t xAt(std::int64_t y) const {
        return topX + roundedDivide((y - topY) * (bottomX - topX), bottomY - topY);
    }
};

Edge edgeOf(const RasterLine& line, const PixelBox& box) {
    const std::int64_t fromX = line.from.x - box.left * subpixels;
    const std::int64_t fromY = line.from.y - box.top * subpixels;
    const std::int64_t toX = line.to.x - box.left * subpixels;
    const std::int64_t toY = line.to.y - box.top * subpixels;
    if (fromY <= toY) {
        return {.topX = fromX, .topY = fromY, .bottomX = toX, .bottomY = toY, .direction = 1};
    }
    return {.topX = toX, .topY = toY, .bottomX = fromX, .bottomY = fromY, .direction = -1};
}

// One piece of an edge inside one cell, its ends xa and xb from the cell's left, of signed height: the cell gets
// twice the area right of the piece, the next cell the rest of the piece's cover, so the running sum carries the
// full cover to every pixel further right.
void addPiece(std::span<std::int64_t> row, std::int64_t cell, std::int64_t xa, std::int64_t xb, std::int64_t height) {
    const std::int64_t right = height * (2 * subpixels - xa - xb);
    row[static_cast<std::size_t>(cell)] += right;
    row[static_cast<std::size_t>(cell + 1)] += height * 2 * subpixels - right;
}

// An edge's piece inside one row, from (x0, y0) down to (x1, y1), split where it crosses from cell to cell; y at each
// crossing rounded, never against the edge's order, so the pieces' heights add up to the row piece's.
void addRowPiece(std::span<std::int64_t> row, std::int64_t x0, std::int64_t y0, std::int64_t x1, std::int64_t y1,
                 std::int64_t direction) {
    const bool rightward = x1 >= x0;
    std::int64_t x = x0;
    std::int64_t y = y0;
    while (true) {
        const std::int64_t cell = rightward ? floorDivide(x, subpixels) : ceilDivide(x, subpixels) - 1;
        const std::int64_t boundary = rightward ? (cell + 1) * subpixels : cell * subpixels;
        const bool last = rightward ? x1 <= boundary : x1 >= boundary;
        const std::int64_t nextX = last ? x1 : boundary;
        const std::int64_t nextY = last ? y1 : y0 + roundedDivide((boundary - x0) * (y1 - y0), x1 - x0);
        addPiece(row, cell, x - cell * subpixels, nextX - cell * subpixels, (nextY - y) * direction);
        if (last) {
            return;
        }
        x = nextX;
        y = nextY;
    }
}

// The band's rows are firstRow onward, rowCount of them, each `stride` cells: the mask's width and two more, for the
// cell right of the last pixel and the one past an edge on the box's right side.
struct Band {
    std::span<std::int64_t> cells;
    std::int64_t stride = 0;
    std::int64_t firstRow = 0;
    std::int64_t rowCount = 0;
};

void addEdge(const Band& band, const Edge& edge) {
    const std::int64_t top = std::max(edge.topY, band.firstRow * subpixels);
    const std::int64_t bottom = std::min(edge.bottomY, (band.firstRow + band.rowCount) * subpixels);
    for (std::int64_t rowTop = floorDivide(top, subpixels) * subpixels; rowTop < bottom; rowTop += subpixels) {
        const std::int64_t y0 = std::max(top, rowTop);
        const std::int64_t y1 = std::min(bottom, rowTop + subpixels);
        const std::int64_t rowIndex = rowTop / subpixels - band.firstRow;
        const auto row =
            band.cells.subspan(static_cast<std::size_t>(rowIndex * band.stride), static_cast<std::size_t>(band.stride));
        addRowPiece(row, edge.xAt(y0), y0, edge.xAt(y1), y1, edge.direction);
    }
}

// The running sum along each row is the winding's area in each pixel: by the non-zero rule its size, at most one
// pixel, to the nearest of 255 levels. FreeType shifts it right instead and clamps 256 to 255, so 99.6% shows full;
// rounding keeps every level as near as it can be.
void writeCoverage(const Band& band, GlyphMask& mask) {
    for (std::int64_t rowIndex = 0; rowIndex < band.rowCount; ++rowIndex) {
        const std::int64_t* cell = band.cells.data() + rowIndex * band.stride;
        std::uint8_t* out = mask.coverage.data() + (band.firstRow + rowIndex) * mask.width;
        std::int64_t sum = 0;
        for (std::int32_t x = 0; x < mask.width; ++x) {
            sum += cell[x];
            const std::int64_t covered = std::min(std::abs(sum), fullPixel);
            out[x] = static_cast<std::uint8_t>((covered * 255 + fullPixel / 2) / fullPixel);
        }
    }
}

} // namespace

std::expected<void, RasterError> Rasterizer::fill(std::span<const RasterLine> lines, GlyphMask& mask) {
    mask.left = 0;
    mask.top = 0;
    mask.width = 0;
    mask.height = 0;
    mask.coverage.clear();
    if (lines.empty()) {
        return {};
    }
    const PixelBox box = boxOf(lines);
    const std::int64_t width = box.right - box.left;
    const std::int64_t height = box.bottom - box.top;
    if (width > maxMaskSide || height > maxMaskSide) {
        return std::unexpected(RasterError::GlyphTooLarge);
    }
    if (width == 0 || height == 0) {
        return {};
    }
    mask.left = static_cast<std::int32_t>(box.left);
    mask.top = static_cast<std::int32_t>(box.top);
    mask.width = static_cast<std::int32_t>(width);
    mask.height = static_cast<std::int32_t>(height);
    mask.coverage.resize(static_cast<std::size_t>(width * height));
    const std::int64_t stride = width + 2;
    for (std::int64_t firstRow = 0; firstRow < height; firstRow += bandRows) {
        const std::int64_t rowCount = std::min(bandRows, height - firstRow);
        cells.assign(static_cast<std::size_t>(stride * rowCount), 0);
        const Band band = {.cells = cells, .stride = stride, .firstRow = firstRow, .rowCount = rowCount};
        for (const RasterLine& line : lines) {
            const Edge edge = edgeOf(line, box);
            if (edge.topY != edge.bottomY) {
                addEdge(band, edge);
            }
        }
        writeCoverage(band, mask);
    }
    return {};
}

} // namespace text
