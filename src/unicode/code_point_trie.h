#pragma once

#include <cstdint>
#include <span>

namespace unicode {

// One byte for every code point, as tools/code_point_trie.py builds it and tools/generate_unicode.py writes it
// (docs/architecture/unicode.md). The layout is ICU's UCPTrie "fast" type over the BMP; above it, one stage of
// 4096-code-point chunks instead of UCPTrie's three, for simplicity.
struct CodePointTrie {
    static constexpr int blockShift = 6;
    static constexpr int chunkShift = 12;
    static constexpr char32_t blockMask = (1u << blockShift) - 1;
    static constexpr char32_t chunkMask = (1u << (chunkShift - blockShift)) - 1;
    static constexpr char32_t asciiLimit = 0x80;
    static constexpr char32_t bmpLimit = 0x10000;

    // The BMP's 1024 block offsets into data, then each chunk's 64.
    std::span<const std::uint16_t> index;
    // For each 4096 code points from U+10000 to highStart: where its chunk starts in index.
    std::span<const std::uint16_t> chunks;
    std::span<const std::uint8_t> data;
    // From here on, and for any number past U+10FFFF, every value is highValue.
    char32_t highStart = bmpLimit;
    std::uint8_t highValue = 0;

    // Inline: text code asks once a character. Safe for any number a page sends: past highStart nothing is read, and
    // the generator checks every offset stays inside its array.
    std::uint8_t get(char32_t codePoint) const {
        if (codePoint < asciiLimit) {
            return data[codePoint];
        }
        if (codePoint < bmpLimit) {
            return data[index[codePoint >> blockShift] + (codePoint & blockMask)];
        }
        if (codePoint < highStart) {
            const std::uint16_t chunk = chunks[(codePoint - bmpLimit) >> chunkShift];
            const std::uint16_t block = index[chunk + ((codePoint >> blockShift) & chunkMask)];
            return data[block + (codePoint & blockMask)];
        }
        return highValue;
    }
};

} // namespace unicode
