#include "text/glyph_data.h"

#include "text/simple_glyph.h"

#include <bit>
#include <format>
#include <stdexcept>

namespace text {

namespace {

constexpr std::size_t glyphHeaderSize = 10;

// Limits on one outline, of shipped parsers, far above real fonts' (docs/research/FONTS.md: at most 27 components,
// 4 deep, 1610 points over 1.45 million glyphs). Components, HarfBuzz's 64 a glyph
// (HB_MAX_COMPOSITE_OPERATIONS_PER_GLYPH): counting every nested one, it bounds the nesting too, as each level is a
// component, so a glyph naming itself ends at 64 deep. Points, OTS's 0xFFFF flattened.
constexpr std::uint32_t maxComponents = 64;
constexpr std::size_t maxPoints = 0xFFFF;

// Composite glyph flags (https://learn.microsoft.com/en-us/typography/opentype/spec/glyf#composite-glyph-description).
constexpr std::uint16_t arg1And2AreWords = 0x0001;
constexpr std::uint16_t argsAreXYValues = 0x0002;
constexpr std::uint16_t weHaveAScale = 0x0008;
constexpr std::uint16_t moreComponents = 0x0020;
constexpr std::uint16_t weHaveAnXAndYScale = 0x0040;
constexpr std::uint16_t weHaveATwoByTwo = 0x0080;
constexpr std::uint16_t scaledComponentOffset = 0x0800;
// Not read: ROUND_XY_TO_GRID (0x0004) and the instructions after the last component (WE_HAVE_INSTRUCTIONS, 0x0100)
// serve hinting, which we do not do; USE_MY_METRICS (0x0200) too, as hmtx holds the composite's advance anyway;
// UNSCALED_COMPONENT_OFFSET (0x1000) is what we do without SCALED_COMPONENT_OFFSET.

// x' = xScale x + scale10 y, y' = scale01 x + yScale y, as the spec names the four.
struct Transform {
    float xScale = 1;
    float scale01 = 0;
    float scale10 = 0;
    float yScale = 1;

    Point apply(float x, float y) const {
        return {.x = xScale * x + scale10 * y, .y = scale01 * x + yScale * y};
    }
};

float f2dot14(std::int16_t value) {
    return static_cast<float>(value) / 16384.0f;
}

// The component's transform at offset, and the bytes it took: one scale, an x and a y scale, or a 2 by 2. Only one
// should be set; with more, the first in that order is read, as fontTools does.
std::optional<Transform> readTransform(base::ByteView bytes, std::size_t& offset, std::uint16_t flags) {
    const std::size_t count = flags & weHaveAScale         ? 1
                              : flags & weHaveAnXAndYScale ? 2
                              : flags & weHaveATwoByTwo    ? 4
                                                           : 0;
    const auto values = bytes.slice(offset, 2 * count);
    if (!values) {
        return std::nullopt;
    }
    offset += 2 * count;
    if (count == 1) {
        const float scale = f2dot14(values->i16(0));
        return Transform{.xScale = scale, .yScale = scale};
    }
    if (count == 2) {
        return Transform{.xScale = f2dot14(values->i16(0)), .yScale = f2dot14(values->i16(2))};
    }
    if (count == 4) {
        return Transform{.xScale = f2dot14(values->i16(0)),
                         .scale01 = f2dot14(values->i16(2)),
                         .scale10 = f2dot14(values->i16(4)),
                         .yScale = f2dot14(values->i16(6))};
    }
    return Transform{};
}

// The two arguments at offset, and the bytes they took: bytes or 16 bits; signed as x, y offsets, unsigned as point
// numbers.
std::optional<std::pair<std::int32_t, std::int32_t>> readArguments(base::ByteView bytes, std::size_t& offset,
                                                                   std::uint16_t flags) {
    const bool words = flags & arg1And2AreWords;
    const bool signedValues = flags & argsAreXYValues;
    const auto arguments = bytes.slice(offset, words ? 4 : 2);
    if (!arguments) {
        return std::nullopt;
    }
    offset += words ? 4 : 2;
    const auto read = [&](std::size_t index) -> std::int32_t {
        if (words) {
            return signedValues ? arguments->i16(2 * index) : arguments->u16(2 * index);
        }
        const std::uint8_t byte = arguments->u8(index);
        return signedValues ? std::bit_cast<std::int8_t>(byte) : byte;
    };
    return std::pair{read(0), read(1)};
}

} // namespace

GlyphData::GlyphData(base::ByteView loca, base::ByteView glyf, base::ByteView hmtx, bool longOffsets,
                     std::uint16_t numGlyphs, std::uint16_t numberOfHMetrics)
    : loca(loca), glyf(glyf), hmtx(hmtx), longOffsets(longOffsets), glyphCount(numGlyphs),
      numberOfHMetrics(numberOfHMetrics) {}

// loca holds numGlyphs + 1 offsets (https://learn.microsoft.com/en-us/typography/opentype/spec/loca); hmtx
// numberOfHMetrics advances and bearings, then a bearing for each later glyph. All 168 faces with glyf on Windows
// and in the test fonts have both at full size (docs/research/FONTS.md).
std::expected<GlyphData, FontError> GlyphData::read(const Font& font) {
    const auto loca = font.directory.find(tagOf("loca"));
    const auto glyf = font.directory.find(tagOf("glyf"));
    const auto hmtx = font.directory.find(tagOf("hmtx"));
    if (!loca || !glyf || !hmtx) {
        return std::unexpected(FontError::MissingTable);
    }
    const bool longOffsets = font.head.indexToLocFormat == 1;
    const std::uint16_t numGlyphs = font.maxp.numGlyphs;
    const std::uint16_t numberOfHMetrics = font.hhea.numberOfHMetrics;
    if (loca->size() < (longOffsets ? 4u : 2u) * (std::size_t{numGlyphs} + 1)) {
        return std::unexpected(FontError::BadLoca);
    }
    if (hmtx->size() < 4u * numberOfHMetrics + 2u * (numGlyphs - numberOfHMetrics)) {
        return std::unexpected(FontError::BadHmtx);
    }
    return GlyphData(*loca, *glyf, *hmtx, longOffsets, numGlyphs, numberOfHMetrics);
}

void GlyphData::requireGlyph(std::uint16_t glyph) const {
    if (glyph >= glyphCount) {
        throw std::out_of_range(std::format("glyph {} of a font of {}", glyph, glyphCount));
    }
}

HorizontalMetrics GlyphData::metrics(std::uint16_t glyph) const {
    requireGlyph(glyph);
    if (glyph < numberOfHMetrics) {
        return {.advanceWidth = hmtx.u16(4 * std::size_t{glyph}),
                .leftSideBearing = hmtx.i16(4 * std::size_t{glyph} + 2)};
    }
    return {
        .advanceWidth = hmtx.u16(4 * (std::size_t{numberOfHMetrics} - 1)),
        .leftSideBearing = hmtx.i16(4 * std::size_t{numberOfHMetrics} + 2 * (std::size_t{glyph} - numberOfHMetrics)),
    };
}

// Short offsets are stored halved. "The offsets must be in ascending order": checked for this glyph alone, a glyph
// whose next offset equals its own having no outline.
std::optional<base::ByteView> GlyphData::glyphBytes(std::uint16_t glyph) const {
    const auto offsetOf = [&](std::size_t index) -> std::uint64_t {
        return longOffsets ? loca.u32(4 * index) : 2u * std::uint64_t{loca.u16(2 * index)};
    };
    const std::uint64_t start = offsetOf(glyph);
    const std::uint64_t end = offsetOf(std::size_t{glyph} + 1);
    // Said, not left to end - start wrapping past glyf's size, which the slice would refuse too.
    if (start > end) {
        return std::nullopt;
    }
    return glyf.slice(start, end - start);
}

std::expected<void, FontError> GlyphData::outline(std::uint16_t glyph, GlyphOutline& out) const {
    requireGlyph(glyph);
    out.clear();
    Budget budget;
    auto appended = appendGlyph(glyph, budget, out);
    if (!appended) {
        out.clear();
    }
    return appended;
}

std::expected<void, FontError> GlyphData::appendGlyph(std::uint16_t glyph, Budget& budget, GlyphOutline& out) const {
    const auto bytes = glyphBytes(glyph);
    if (!bytes) {
        return std::unexpected(FontError::BadGlyph);
    }
    if (bytes->size() == 0) {
        return {};
    }
    if (bytes->size() < glyphHeaderSize) {
        return std::unexpected(FontError::BadGlyph);
    }
    // "If the number of contours is greater than or equal to zero, this is a simple glyph. If negative, this is a
    // composite glyph"; the box after it is not read, as the outline holds the points themselves.
    const std::int16_t numberOfContours = bytes->i16(0);
    if (numberOfContours >= 0) {
        return appendSimpleGlyph(*bytes, static_cast<std::uint16_t>(numberOfContours), maxPoints, out);
    }
    return appendComposite(*bytes, budget, out);
}

// Each component flattened in turn: its outline appended, transformed, then moved, by its x, y offset (transformed
// too with SCALED_COMPONENT_OFFSET), or so its point lands on the composite's point so far, matched after the
// transform as fontTools does. Point numbers count from the composite's own first point.
std::expected<void, FontError> GlyphData::appendComposite(base::ByteView bytes, Budget& budget,
                                                          GlyphOutline& out) const {
    const std::size_t compositeStart = out.points.size();
    std::size_t offset = glyphHeaderSize;
    bool more = true;
    while (more) {
        const auto header = bytes.slice(offset, 4);
        if (!header) {
            return std::unexpected(FontError::BadGlyph);
        }
        const std::uint16_t flags = header->u16(0);
        const std::uint16_t component = header->u16(2);
        offset += 4;
        if (++budget.components > maxComponents) {
            return std::unexpected(FontError::GlyphTooComplex);
        }
        const auto arguments = readArguments(bytes, offset, flags);
        const auto transform = arguments ? readTransform(bytes, offset, flags) : std::nullopt;
        if (!transform || component >= glyphCount) {
            return std::unexpected(FontError::BadGlyph);
        }
        const std::size_t componentStart = out.points.size();
        if (auto appended = appendGlyph(component, budget, out); !appended) {
            return appended;
        }
        const bool transformed = flags & (weHaveAScale | weHaveAnXAndYScale | weHaveATwoByTwo);
        for (std::size_t index = componentStart; transformed && index < out.points.size(); ++index) {
            const Point moved = transform->apply(out.points[index].x, out.points[index].y);
            out.points[index].x = moved.x;
            out.points[index].y = moved.y;
        }
        Point move;
        if (flags & argsAreXYValues) {
            const auto x = static_cast<float>(arguments->first);
            const auto y = static_cast<float>(arguments->second);
            move = transformed && (flags & scaledComponentOffset) ? transform->apply(x, y) : Point{.x = x, .y = y};
        } else {
            const std::size_t parent = compositeStart + static_cast<std::size_t>(arguments->first);
            const std::size_t child = componentStart + static_cast<std::size_t>(arguments->second);
            if (parent >= componentStart || child >= out.points.size()) {
                return std::unexpected(FontError::BadGlyph);
            }
            move = {.x = out.points[parent].x - out.points[child].x, .y = out.points[parent].y - out.points[child].y};
        }
        for (std::size_t index = componentStart; index < out.points.size(); ++index) {
            out.points[index].x += move.x;
            out.points[index].y += move.y;
        }
        more = flags & moreComponents;
    }
    return {};
}

} // namespace text
