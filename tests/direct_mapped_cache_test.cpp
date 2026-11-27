#include "test.h"

#include "base/direct_mapped_cache.h"

#include <cstdint>
#include <optional>

// The direct-mapped cache: a miss when empty, a hit for the key kept, a key sharing its slot forgetting the other, a
// key or value too wide never kept, and the slot widths HarfBuzz's caches have.

namespace {

using ClassCache = base::DirectMappedCache<16, 3>;

// 512 bytes, as HarfBuzz's glyph_props_cache; a cmap's (21-bit code points to 16-bit glyphs) 1 KB.
static_assert(sizeof(ClassCache) == 512);
static_assert(sizeof(base::DirectMappedCache<21, 16>) == 1024);

// What get finds, nothing on a miss: the tests read as optionals, which the cache itself does not return (its header).
template <unsigned keyBits, unsigned valueBits>
std::optional<std::uint32_t> lookUp(const base::DirectMappedCache<keyBits, valueBits>& cache, std::uint32_t key) {
    std::uint32_t value = 0;
    if (!cache.get(key, value)) {
        return std::nullopt;
    }
    return value;
}

} // namespace

TEST(directMappedCacheEmptyMisses) {
    const ClassCache cache;
    CHECK(lookUp(cache, 0) == std::nullopt);
    CHECK(lookUp(cache, 5) == std::nullopt);
    CHECK(lookUp(cache, 65535) == std::nullopt);
}

// Keys 5 and 261 share slot 5: the later one kept, the other a miss, asked either way round.
TEST(directMappedCacheSharedSlot) {
    ClassCache cache;
    cache.set(5, 3);
    CHECK(lookUp(cache, 5) == 3u);
    CHECK(lookUp(cache, 261) == std::nullopt);
    cache.set(261, 1);
    CHECK(lookUp(cache, 261) == 1u);
    CHECK(lookUp(cache, 5) == std::nullopt);
    cache.set(6, 0);
    CHECK(lookUp(cache, 6) == 0u);
    CHECK(lookUp(cache, 261) == 1u);
}

// A value past 3 bits or a key past 16 is not kept, and leaves the slot as it was: value 8 for key 5 would read as
// value 0 for key 261, its high bit taken for the key's.
TEST(directMappedCacheTooWide) {
    ClassCache cache;
    cache.set(0, 2);
    cache.set(5, 8);
    cache.set(65536, 1);
    CHECK(lookUp(cache, 5) == std::nullopt);
    CHECK(lookUp(cache, 261) == std::nullopt);
    CHECK(lookUp(cache, 65536) == std::nullopt);
    CHECK(lookUp(cache, 0) == 2u);
    cache.set(5, 7);
    CHECK(lookUp(cache, 5) == 7u);
}

TEST(directMappedCacheClear) {
    ClassCache cache;
    cache.set(5, 3);
    cache.clear();
    CHECK(lookUp(cache, 5) == std::nullopt);
}

// Bits filling the slot exactly: an empty slot is a miss, though its all ones would read as key 65535's value 255;
// that key and value, kept, look empty, a miss too, as in HarfBuzz.
TEST(directMappedCacheFullSlot) {
    base::DirectMappedCache<16, 8> cache;
    CHECK(lookUp(cache, 65535) == std::nullopt);
    cache.set(65535, 255);
    CHECK(lookUp(cache, 65535) == std::nullopt);
    cache.set(65535, 254);
    CHECK(lookUp(cache, 65535) == 254u);
}
