#pragma once

#include "text/glyph_data.h"
#include "text/glyph_outline.h"
#include "text/raster_line.h"
#include "text/rasterizer.h"

#include <cstddef>
#include <cstdint>
#include <list>
#include <unordered_map>
#include <vector>

namespace text {

// A font face as the cache knows it: a number whoever opens fonts hands out, one a face, not reused while the cache
// may hold its glyphs. A path would be a poor name: one file can be opened twice, and web fonts have none.
using FaceId = std::uint32_t;

// Sizes are kept in 1/64 px, as FreeType's 26.6, so keys compare exactly and sizes a hair apart share masks.
inline constexpr std::uint32_t sizeUnitsPerPixel = 64;

// Glyphs are drawn 0, 1, 2 or 3 quarter pixels right of a whole pixel, as Skia and WebRender without hinting.
inline constexpr std::uint8_t phaseCount = 4;

// Masks wider or taller than this are drawn each time, not kept: Skia's limit (kSkSideTooBigForAtlas).
inline constexpr std::int32_t maxCachedSide = 256;

// What an entry costs beyond its coverage bytes, so the budget counts the RAM it takes: the entry, its list and map
// nodes, a bucket and the allocator's headers, rounded up (GlyphCache's constructor checks the parts fit).
inline constexpr std::uint64_t glyphEntryOverheadBytes = 192;

struct GlyphKey {
    FaceId face = 0;
    // The em's size in 1/64 px.
    std::uint32_t size = 0;
    std::uint16_t glyph = 0;
    // Quarter pixels right, below phaseCount.
    std::uint8_t phase = 0;

    bool operator==(const GlyphKey&) const = default;
};

struct GlyphCacheCounters {
    std::uint64_t hits = 0;
    std::uint64_t misses = 0;
    std::uint64_t evictions = 0;
    // Glyphs that drew nothing: refused by the font or the rasterizer.
    std::uint64_t refusals = 0;
    std::uint64_t entries = 0;
    // Coverage bytes plus glyphEntryOverheadBytes an entry; never past the budget.
    std::uint64_t bytes = 0;
};

/*
 * Glyph masks drawn once and kept, as Skia's strike cache (docs/architecture/rasterizer.md): least recently used out
 * first, at least a quarter of the budget at a time, so a full cache does not purge on every new glyph. A lookup
 * costs the same however full it is; idle, it costs nothing.
 */
class GlyphCache {
public:
    explicit GlyphCache(std::uint64_t budgetBytes);

    // The glyph's mask, drawn from glyphs' outline on a miss; empty, and kept, when the font or rasterizer refuses
    // it. Valid until the cache is next used. unitsPerEm is the face's (head), never 0. A phase past phaseCount
    // throws std::invalid_argument, a glyph past glyphs' count std::out_of_range.
    const GlyphMask& mask(const GlyphKey& key, const GlyphData& glyphs, std::uint16_t unitsPerEm);

    // Drops the least recently used entries until a quarter of the new budget is free, when over it.
    void setBudget(std::uint64_t bytes);
    // Drops every entry and the drawing buffers, as when the window is hidden.
    void clear();

    const GlyphCacheCounters& counters() const {
        return counts;
    }

private:
    struct Entry {
        GlyphKey key;
        GlyphMask mask;
    };

    struct KeyHash {
        std::size_t operator()(const GlyphKey& key) const;
    };

    // Into drawn; false when the font or the rasterizer refuses the glyph.
    bool draw(const GlyphKey& key, const GlyphData& glyphs, std::uint16_t unitsPerEm);
    void keepDrawn(const GlyphKey& key);
    void evictDownTo(std::uint64_t bytes);

    std::uint64_t budget = 0;
    GlyphCacheCounters counts;
    // Most recently used first; the map finds an entry's place in it.
    std::list<Entry> entries;
    std::unordered_map<GlyphKey, std::list<Entry>::iterator, KeyHash> index;

    // Drawing's buffers, kept between misses so drawing allocates nothing once they have grown.
    GlyphOutline outline;
    std::vector<PathSegment> segments;
    std::vector<RasterLine> lines;
    Rasterizer rasterizer;
    GlyphMask drawn;
};

} // namespace text
