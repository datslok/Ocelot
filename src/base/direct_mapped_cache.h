#pragma once

#include <array>
#include <cstdint>
#include <type_traits>

namespace base {

// HarfBuzz's hb_cache_t (hb-cache.hh): small values by small keys, one slot each for 2^slotBits keys. A key's low
// slotBits pick its slot; the slot keeps the key's high bits beside the value, so asking is one read and one compare.
// A key or value too wide is never kept, and a key sharing its slot with a later one is forgotten. Each slot is the
// smallest unsigned integer holding both, all ones when empty.
template <unsigned keyBits, unsigned valueBits, unsigned slotBits = 8>
class DirectMappedCache {
    static_assert(keyBits >= slotBits && keyBits < 32 && valueBits < 32);
    static constexpr unsigned entryBits = keyBits - slotBits + valueBits;
    static_assert(entryBits <= 32);
    using Entry = std::conditional_t<entryBits <= 8, std::uint8_t,
                                     std::conditional_t<entryBits <= 16, std::uint16_t, std::uint32_t>>;

public:
    DirectMappedCache() {
        clear();
    }

    void clear() {
        entries.fill(empty);
    }

    // Whether the key's value is kept, written to value when it is. A bool and a reference, as HarfBuzz's, not an
    // optional: GCC built the optional on the stack in two stores read back as one load, which the CPU cannot forward,
    // so each hit cost 8.5 ns instead of 0.7 (bench-shaping, shaping.md).
    bool get(std::uint32_t key, std::uint32_t& value) const {
        if ((key >> keyBits) != 0) {
            return false;
        }
        const Entry entry = entries[key & slotMask];
        // An empty slot reads as a miss; when the bits fill the slot exactly, a key and value of all ones look empty
        // and are a miss too, as in HarfBuzz.
        if (entry == empty || (entry >> valueBits) != (key >> slotBits)) {
            return false;
        }
        value = entry & valueMask;
        return true;
    }

    // Keeps the value for the key in the key's slot, unless either is too wide.
    void set(std::uint32_t key, std::uint32_t value) {
        if ((key >> keyBits) != 0 || (value >> valueBits) != 0) {
            return;
        }
        entries[key & slotMask] = static_cast<Entry>(((key >> slotBits) << valueBits) | value);
    }

private:
    static constexpr std::uint32_t slotMask = (std::uint32_t{1} << slotBits) - 1;
    static constexpr std::uint32_t valueMask = (std::uint32_t{1} << valueBits) - 1;
    static constexpr Entry empty = static_cast<Entry>(~Entry{0});

    std::array<Entry, std::size_t{1} << slotBits> entries;
};

} // namespace base
