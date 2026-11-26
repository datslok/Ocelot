#include "font_dump.h"
#include "test.h"

#include "base/byte_view.h"
#include "text/character_map.h"
#include "text/flatten.h"
#include "text/font.h"
#include "text/glyph_cache.h"
#include "text/glyph_data.h"
#include "text/glyph_outline.h"
#include "text/rasterizer.h"

#include <cstdint>
#include <stdexcept>
#include <vector>

// The glyph cache: masks as the rasterizer draws them, each part of the key its own entry, least recently used out
// first and a quarter at a time, the budget kept, big glyphs and refusals, clearing.

namespace {

// A test font opened for the cache. Ahem's X is its em square, so at 10 px its mask is 10 by 10.
struct OpenedFont {
    explicit OpenedFont(const test::TestFont& testFont)
        : bytes(test::readFontBytes(testFont)), font(*text::openFont(base::ByteView(bytes))),
          glyphs(*text::GlyphData::read(font)), map(*text::readCharacterMap(font)) {}

    std::uint16_t glyph(char32_t character) const {
        return map.glyphFor(character);
    }

    std::uint16_t unitsPerEm() const {
        return font.head.unitsPerEm;
    }

    std::vector<std::uint8_t> bytes;
    text::Font font;
    text::GlyphData glyphs;
    text::CharacterMap map;
};

text::GlyphKey keyOf(std::uint16_t glyph, std::uint32_t pixels, std::uint8_t phase = 0, text::FaceId face = 0) {
    return {.face = face, .size = pixels * text::sizeUnitsPerPixel, .glyph = glyph, .phase = phase};
}

// The glyph drawn straight by flatten and the rasterizer, the cache's answer to compare against.
text::GlyphMask drawnDirectly(const OpenedFont& font, std::uint16_t glyph, double pixels, std::int32_t phase) {
    text::GlyphOutline outline;
    if (!font.glyphs.outline(glyph, outline)) {
        test::recordFailure(__FILE__, __LINE__, "glyph refused");
    }
    std::vector<text::PathSegment> segments;
    text::appendSegments(outline, segments);
    std::vector<text::RasterLine> lines;
    const text::GlyphPlacement placement = {.pixelsPerUnit = pixels / font.unitsPerEm(), .x = phase};
    if (!text::flatten(segments, placement, lines)) {
        test::recordFailure(__FILE__, __LINE__, "flatten refused the glyph");
    }
    text::Rasterizer rasterizer;
    text::GlyphMask mask;
    if (!rasterizer.fill(lines, mask)) {
        test::recordFailure(__FILE__, __LINE__, "fill refused the lines");
    }
    return mask;
}

bool sameMask(const text::GlyphMask& actual, const text::GlyphMask& expected) {
    return actual.left == expected.left && actual.top == expected.top && actual.width == expected.width &&
           actual.height == expected.height && actual.coverage == expected.coverage;
}

// Ahem's X at 10 px: 100 coverage bytes and the entry.
constexpr std::uint64_t tenPixelSquareCost = 100 + text::glyphEntryOverheadBytes;

bool maskThrows(text::GlyphCache& cache, const text::GlyphKey& key, const OpenedFont& font, std::uint16_t unitsPerEm) {
    try {
        cache.mask(key, font.glyphs, unitsPerEm);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

} // namespace

TEST(glyphCacheMissesThenHits) {
    const OpenedFont ahem(test::ahem);
    text::GlyphCache cache(1 << 20);
    const std::uint16_t square = ahem.glyph(U'X');
    CHECK(sameMask(cache.mask(keyOf(square, 10), ahem.glyphs, ahem.unitsPerEm()), drawnDirectly(ahem, square, 10, 0)));
    CHECK_EQUAL(cache.counters().misses, 1u);
    CHECK_EQUAL(cache.counters().hits, 0u);
    CHECK_EQUAL(cache.counters().entries, 1u);
    CHECK_EQUAL(cache.counters().bytes, tenPixelSquareCost);

    CHECK(sameMask(cache.mask(keyOf(square, 10), ahem.glyphs, ahem.unitsPerEm()), drawnDirectly(ahem, square, 10, 0)));
    CHECK_EQUAL(cache.counters().misses, 1u);
    CHECK_EQUAL(cache.counters().hits, 1u);
    CHECK_EQUAL(cache.counters().bytes, tenPixelSquareCost);
}

// 10.5 px is 672 sixty-fourths; phase 2 is half a pixel right.
TEST(glyphCacheDrawsTheKeysSizeAndPhase) {
    const OpenedFont dejaVu(test::dejaVuSans);
    text::GlyphCache cache(1 << 20);
    const std::uint16_t letter = dejaVu.glyph(U'a');
    const text::GlyphKey key = {.face = 0, .size = 672, .glyph = letter, .phase = 2};
    CHECK(sameMask(cache.mask(key, dejaVu.glyphs, dejaVu.unitsPerEm()),
                   drawnDirectly(dejaVu, letter, 10.5, text::subpixelsPerPixel / 2)));
}

TEST(glyphCacheKeepsEachPartOfTheKeyApart) {
    const OpenedFont ahem(test::ahem);
    text::GlyphCache cache(1 << 20);
    const std::uint16_t square = ahem.glyph(U'X');
    const std::vector<text::GlyphKey> keys = {keyOf(square, 10), keyOf(square, 10, 0, 1), keyOf(square, 11),
                                              keyOf(ahem.glyph(U'p'), 10), keyOf(square, 10, 3)};
    for (const text::GlyphKey& key : keys) {
        cache.mask(key, ahem.glyphs, ahem.unitsPerEm());
    }
    CHECK_EQUAL(cache.counters().misses, 5u);
    CHECK_EQUAL(cache.counters().entries, 5u);
    for (const text::GlyphKey& key : keys) {
        cache.mask(key, ahem.glyphs, ahem.unitsPerEm());
    }
    CHECK_EQUAL(cache.counters().hits, 5u);
}

// Room for four squares: faces 1 to 4 fill it, face 1 is used again, so face 5 pushes out 2 and 3, the least
// recently used, two at once to free a quarter, though one would make room.
TEST(glyphCacheDropsTheLeastRecentlyUsedAQuarterAtOnce) {
    const OpenedFont ahem(test::ahem);
    text::GlyphCache cache(4 * tenPixelSquareCost);
    const std::uint16_t square = ahem.glyph(U'X');
    for (text::FaceId face = 1; face <= 4; ++face) {
        cache.mask(keyOf(square, 10, 0, face), ahem.glyphs, ahem.unitsPerEm());
    }
    CHECK_EQUAL(cache.counters().evictions, 0u);
    cache.mask(keyOf(square, 10, 0, 1), ahem.glyphs, ahem.unitsPerEm());
    cache.mask(keyOf(square, 10, 0, 5), ahem.glyphs, ahem.unitsPerEm());
    CHECK_EQUAL(cache.counters().evictions, 2u);
    CHECK_EQUAL(cache.counters().entries, 3u);
    CHECK_EQUAL(cache.counters().bytes, 3 * tenPixelSquareCost);

    const std::uint64_t missesBefore = cache.counters().misses;
    for (text::FaceId face : {1u, 4u, 5u}) {
        cache.mask(keyOf(square, 10, 0, face), ahem.glyphs, ahem.unitsPerEm());
    }
    CHECK_EQUAL(cache.counters().misses, missesBefore);
    cache.mask(keyOf(square, 10, 0, 2), ahem.glyphs, ahem.unitsPerEm());
    CHECK_EQUAL(cache.counters().misses, missesBefore + 1);
}

TEST(glyphCacheStaysWithinItsBudget) {
    const OpenedFont dejaVu(test::dejaVuSans);
    constexpr std::uint64_t budget = 5000;
    text::GlyphCache cache(budget);
    bool within = true;
    for (std::uint32_t pixels = 8; pixels <= 20; ++pixels) {
        for (char32_t character = U'a'; character <= U'z'; ++character) {
            cache.mask(keyOf(dejaVu.glyph(character), pixels), dejaVu.glyphs, dejaVu.unitsPerEm());
            within = within && cache.counters().bytes <= budget;
        }
    }
    CHECK(within);
    CHECK(cache.counters().evictions > 0);
    CHECK(cache.counters().entries > 0);
}

// Ahem's glyph 0 is 750 by 800 units on the baseline: 240 by 256 px at 320 px, kept; at 321 px 257 tall, not.
TEST(glyphCacheDrawsButDoesNotKeepBigGlyphs) {
    const OpenedFont ahem(test::ahem);
    text::GlyphCache cache(1 << 20);
    const text::GlyphMask& tallest = cache.mask(keyOf(0, 320), ahem.glyphs, ahem.unitsPerEm());
    CHECK_EQUAL(tallest.height, text::maxCachedSide);
    CHECK_EQUAL(cache.counters().entries, 1u);

    CHECK(sameMask(cache.mask(keyOf(0, 321), ahem.glyphs, ahem.unitsPerEm()), drawnDirectly(ahem, 0, 321, 0)));
    CHECK_EQUAL(cache.counters().entries, 1u);
    cache.mask(keyOf(0, 321), ahem.glyphs, ahem.unitsPerEm());
    CHECK_EQUAL(cache.counters().misses, 3u);
}

TEST(glyphCacheDrawsButDoesNotKeepWhatOutgrowsTheBudget) {
    const OpenedFont ahem(test::ahem);
    text::GlyphCache cache(tenPixelSquareCost - 1);
    const std::uint16_t square = ahem.glyph(U'X');
    CHECK(sameMask(cache.mask(keyOf(square, 10), ahem.glyphs, ahem.unitsPerEm()), drawnDirectly(ahem, square, 10, 0)));
    CHECK_EQUAL(cache.counters().entries, 0u);
    CHECK_EQUAL(cache.counters().bytes, 0u);
}

// A size of 67 million px puts points past the rasterizer's limit: nothing drawn, and kept so, not tried again.
TEST(glyphCacheKeepsRefusalsEmpty) {
    const OpenedFont ahem(test::ahem);
    text::GlyphCache cache(1 << 20);
    const std::uint16_t square = ahem.glyph(U'X');
    cache.mask(keyOf(square, 300), ahem.glyphs, ahem.unitsPerEm());
    const text::GlyphKey huge = {.face = 0, .size = 0xFFFFFFFF, .glyph = square, .phase = 0};
    const text::GlyphMask& refused = cache.mask(huge, ahem.glyphs, ahem.unitsPerEm());
    CHECK_EQUAL(refused.width, 0);
    CHECK_EQUAL(refused.height, 0);
    CHECK(refused.coverage.empty());
    CHECK_EQUAL(cache.counters().refusals, 1u);
    CHECK_EQUAL(cache.counters().entries, 1u);
    CHECK_EQUAL(cache.counters().bytes, text::glyphEntryOverheadBytes);

    cache.mask(huge, ahem.glyphs, ahem.unitsPerEm());
    CHECK_EQUAL(cache.counters().refusals, 1u);
    CHECK_EQUAL(cache.counters().hits, 1u);
}

TEST(glyphCacheClearDropsEverything) {
    const OpenedFont ahem(test::ahem);
    text::GlyphCache cache(1 << 20);
    const std::uint16_t square = ahem.glyph(U'X');
    cache.mask(keyOf(square, 10), ahem.glyphs, ahem.unitsPerEm());
    cache.mask(keyOf(square, 12), ahem.glyphs, ahem.unitsPerEm());
    cache.clear();
    CHECK_EQUAL(cache.counters().entries, 0u);
    CHECK_EQUAL(cache.counters().bytes, 0u);
    cache.mask(keyOf(square, 10), ahem.glyphs, ahem.unitsPerEm());
    CHECK_EQUAL(cache.counters().misses, 3u);
}

// Four squares, 1168 bytes, into 600: down to 450 leaves one, the most recently used.
TEST(glyphCacheSetBudgetDropsTheOldest) {
    const OpenedFont ahem(test::ahem);
    text::GlyphCache cache(1 << 20);
    const std::uint16_t square = ahem.glyph(U'X');
    for (text::FaceId face = 1; face <= 4; ++face) {
        cache.mask(keyOf(square, 10, 0, face), ahem.glyphs, ahem.unitsPerEm());
    }
    cache.setBudget(1 << 20);
    CHECK_EQUAL(cache.counters().entries, 4u);
    cache.setBudget(600);
    CHECK_EQUAL(cache.counters().entries, 1u);
    CHECK_EQUAL(cache.counters().evictions, 3u);
    cache.mask(keyOf(square, 10, 0, 4), ahem.glyphs, ahem.unitsPerEm());
    CHECK_EQUAL(cache.counters().hits, 1u);
}

TEST(glyphCacheRefusesTheCallersMistakes) {
    const OpenedFont ahem(test::ahem);
    text::GlyphCache cache(1 << 20);
    const std::uint16_t square = ahem.glyph(U'X');
    CHECK(maskThrows(cache, keyOf(square, 10, text::phaseCount), ahem, ahem.unitsPerEm()));
    CHECK(maskThrows(cache, keyOf(square, 10), ahem, 0));
    CHECK_EQUAL(cache.counters().entries, 0u);
}
