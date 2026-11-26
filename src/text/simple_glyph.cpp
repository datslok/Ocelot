#include "text/simple_glyph.h"

#include <optional>

namespace text {

namespace {

// https://learn.microsoft.com/en-us/typography/opentype/spec/glyf#simple-glyph-description
constexpr std::size_t glyphHeaderSize = 10;
constexpr std::uint8_t onCurvePoint = 0x01;
constexpr std::uint8_t xShortVector = 0x02;
constexpr std::uint8_t yShortVector = 0x04;
constexpr std::uint8_t repeatFlag = 0x08;
constexpr std::uint8_t xIsSameOrPositiveXShortVector = 0x10;
constexpr std::uint8_t yIsSameOrPositiveYShortVector = 0x20;
// OVERLAP_SIMPLE (0x40) only tells a rasterizer contours overlap, which ours handles anyway; bit 7 is reserved.

// The bytes a coordinate takes: 1 when short, 0 when the same as before, else 2.
std::size_t coordinateSize(std::uint8_t flag, std::uint8_t shortBit, std::uint8_t sameOrPositiveBit) {
    if (flag & shortBit) {
        return 1;
    }
    return flag & sameOrPositiveBit ? 0 : 2;
}

// The delta at offset, and the bytes it took.
std::int32_t readDelta(base::ByteView bytes, std::size_t& offset, std::uint8_t flag, std::uint8_t shortBit,
                       std::uint8_t sameOrPositiveBit) {
    if (flag & shortBit) {
        const std::int32_t magnitude = bytes.u8(offset++);
        return flag & sameOrPositiveBit ? magnitude : -magnitude;
    }
    if (flag & sameOrPositiveBit) {
        return 0;
    }
    const std::int32_t delta = bytes.i16(offset);
    offset += 2;
    return delta;
}

// Calls each(flag) for every point's flag, a repeated flag once for each of its points; the offset past the flags,
// or nothing when they run past the glyph or a repeat past the points.
template <typename Each>
std::optional<std::size_t> walkFlags(base::ByteView bytes, std::size_t offset, std::uint32_t pointCount, Each each) {
    std::uint32_t remaining = pointCount;
    while (remaining > 0) {
        if (offset >= bytes.size()) {
            return std::nullopt;
        }
        const std::uint8_t flag = bytes.u8(offset++);
        std::uint32_t times = 1;
        if (flag & repeatFlag) {
            if (offset >= bytes.size()) {
                return std::nullopt;
            }
            times += bytes.u8(offset++);
        }
        if (times > remaining) {
            return std::nullopt;
        }
        for (std::uint32_t time = 0; time < times; ++time) {
            each(flag);
        }
        remaining -= times;
    }
    return offset;
}

} // namespace

// The glyph's layout: endPtsOfContours, instructionLength and the instructions (not run: we do not hint), the flags,
// then every x delta, then every y delta. The flags are walked twice: first to learn where the y deltas start and
// that they fit, then to read both arrays, so no flag is stored.
std::expected<void, FontError> appendSimpleGlyph(base::ByteView bytes, std::uint16_t numberOfContours,
                                                 std::size_t maxPoints, GlyphOutline& out) {
    const auto ends = bytes.slice(glyphHeaderSize, std::uint64_t{2} * numberOfContours);
    if (!ends) {
        return std::unexpected(FontError::BadGlyph);
    }
    const std::size_t firstPoint = out.points.size();
    std::uint32_t pointCount = 0;
    for (std::uint16_t contour = 0; contour < numberOfContours; ++contour) {
        const std::uint32_t lastPoint = ends->u16(2 * contour);
        // Each contour ends past the one before, so each has a point.
        if (contour > 0 && lastPoint < pointCount) {
            return std::unexpected(FontError::BadGlyph);
        }
        pointCount = lastPoint + 1;
    }
    if (firstPoint + pointCount > maxPoints) {
        return std::unexpected(FontError::GlyphTooComplex);
    }
    const std::size_t instructionLengthAt = glyphHeaderSize + 2 * std::size_t{numberOfContours};
    // Instructions running past the glyph need no check of their own: the flags after them then fail to read.
    const auto instructionLength = bytes.slice(instructionLengthAt, 2);
    if (!instructionLength) {
        return std::unexpected(FontError::BadGlyph);
    }
    std::size_t xSize = 0;
    std::size_t ySize = 0;
    const std::size_t flagsAt = instructionLengthAt + 2 + instructionLength->u16(0);
    const auto flagsEnd = walkFlags(bytes, flagsAt, pointCount, [&](std::uint8_t flag) {
        xSize += coordinateSize(flag, xShortVector, xIsSameOrPositiveXShortVector);
        ySize += coordinateSize(flag, yShortVector, yIsSameOrPositiveYShortVector);
    });
    if (!flagsEnd || !bytes.slice(*flagsEnd, std::uint64_t{xSize} + ySize)) {
        return std::unexpected(FontError::BadGlyph);
    }
    std::size_t xAt = *flagsEnd;
    std::size_t yAt = *flagsEnd + xSize;
    std::int32_t x = 0;
    std::int32_t y = 0;
    walkFlags(bytes, flagsAt, pointCount, [&](std::uint8_t flag) {
        x += readDelta(bytes, xAt, flag, xShortVector, xIsSameOrPositiveXShortVector);
        y += readDelta(bytes, yAt, flag, yShortVector, yIsSameOrPositiveYShortVector);
        out.points.push_back({
            .x = static_cast<float>(x),
            .y = static_cast<float>(y),
            .onCurve = (flag & onCurvePoint) != 0,
        });
    });
    for (std::uint16_t contour = 0; contour < numberOfContours; ++contour) {
        out.contourEnds.push_back(static_cast<std::uint32_t>(firstPoint + ends->u16(2 * contour)));
    }
    return {};
}

} // namespace text
