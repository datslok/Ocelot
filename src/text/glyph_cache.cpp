#include "text/glyph_cache.h"

#include "base/hash.h"
#include "text/flatten.h"

#include <stdexcept>

namespace text {

namespace {

std::uint64_t costOf(const GlyphMask& mask) {
    return mask.coverage.size() + glyphEntryOverheadBytes;
}

// Skia purges at least a quarter of its budget at a time (SkStrikeCache, "no small purges!").
std::uint64_t afterPurge(std::uint64_t budget) {
    return budget - budget / 4;
}

void makeEmpty(GlyphMask& mask) {
    mask.left = 0;
    mask.top = 0;
    mask.width = 0;
    mask.height = 0;
    mask.coverage.clear();
}

} // namespace

std::size_t GlyphCache::KeyHash::operator()(const GlyphKey& key) const {
    base::Fnv1aHash hash;
    hash.add(key.face);
    hash.add(key.size);
    hash.add(key.glyph);
    hash.add(key.phase);
    return static_cast<std::size_t>(hash.value);
}

GlyphCache::GlyphCache(std::uint64_t budgetBytes) : budget(budgetBytes) {
    // The entry, its list node's two links, its map node (key, place, next link and the hash libstdc++ keeps), one
    // bucket, and a 16-byte allocator header for each of the two nodes.
    constexpr std::size_t entryParts = sizeof(Entry) + 2 * sizeof(void*) + sizeof(GlyphKey) +
                                       sizeof(std::list<Entry>::iterator) + 2 * sizeof(void*) + sizeof(void*) + 2 * 16;
    static_assert(entryParts <= glyphEntryOverheadBytes);
}

const GlyphMask& GlyphCache::mask(const GlyphKey& key, const GlyphData& glyphs, std::uint16_t unitsPerEm) {
    if (key.phase >= phaseCount) {
        throw std::invalid_argument("glyph phase past phaseCount");
    }
    if (unitsPerEm == 0) {
        throw std::invalid_argument("unitsPerEm of 0");
    }
    if (const auto found = index.find(key); found != index.end()) {
        ++counts.hits;
        entries.splice(entries.begin(), entries, found->second);
        return found->second->mask;
    }
    ++counts.misses;
    if (!draw(key, glyphs, unitsPerEm)) {
        ++counts.refusals;
        makeEmpty(drawn);
    }
    const bool small = drawn.width <= maxCachedSide && drawn.height <= maxCachedSide;
    if (!small || costOf(drawn) > budget) {
        return drawn;
    }
    keepDrawn(key);
    return entries.front().mask;
}

void GlyphCache::setBudget(std::uint64_t bytes) {
    budget = bytes;
    if (counts.bytes > budget) {
        evictDownTo(afterPurge(budget));
    }
}

void GlyphCache::clear() {
    index = {};
    entries.clear();
    counts.entries = 0;
    counts.bytes = 0;
    // The drawing buffers too, up to a megabyte after a big glyph: a hidden window gives its RAM back.
    outline = {};
    segments = {};
    lines = {};
    rasterizer = {};
    drawn = {};
}

bool GlyphCache::draw(const GlyphKey& key, const GlyphData& glyphs, std::uint16_t unitsPerEm) {
    if (!glyphs.outline(key.glyph, outline)) {
        return false;
    }
    segments.clear();
    appendSegments(outline, segments);
    const GlyphPlacement placement = {
        .pixelsPerUnit = static_cast<double>(key.size) / (static_cast<double>(sizeUnitsPerPixel) * unitsPerEm),
        .x = key.phase * (subpixelsPerPixel / phaseCount),
    };
    if (!flatten(segments, placement, lines)) {
        return false;
    }
    return rasterizer.fill(lines, drawn).has_value();
}

// A copy of drawn, so the entry holds its bytes only and drawn keeps its room for the next miss.
void GlyphCache::keepDrawn(const GlyphKey& key) {
    const std::uint64_t cost = costOf(drawn);
    if (counts.bytes + cost > budget) {
        const std::uint64_t room = afterPurge(budget);
        evictDownTo(cost < room ? room - cost : 0);
    }
    entries.push_front({.key = key, .mask = drawn});
    index.emplace(key, entries.begin());
    ++counts.entries;
    counts.bytes += cost;
}

void GlyphCache::evictDownTo(std::uint64_t bytes) {
    while (counts.bytes > bytes && !entries.empty()) {
        index.erase(entries.back().key);
        counts.bytes -= costOf(entries.back().mask);
        entries.pop_back();
        --counts.entries;
        ++counts.evictions;
    }
}

} // namespace text
