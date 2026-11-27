#pragma once

#include <array>
#include <cstdint>

namespace text {

// HarfBuzz's set digest (hb-set-digest.hh, docs/research/SHAPING.md): a filter of glyph ids that may say a glyph is
// in it when it is not, but never that it is not when it is. A lookup or subtable whose digest rejects a glyph, or
// shares nothing with a run's, cannot apply there, so its Coverage is not searched. Three masks: a glyph sets, in
// each, the bit its id shifted by that mask's shift picks from its low 6 bits.
class GlyphDigest {
public:
    // A digest that may have every glyph: for a set it cannot tell apart from all of them.
    static GlyphDigest full() {
        GlyphDigest digest;
        digest.masks.fill(allBits);
        return digest;
    }

    void add(std::uint16_t glyph) {
        for (std::size_t index = 0; index < shifts.size(); ++index) {
            masks[index] |= bitOf(glyph, shifts[index]);
        }
    }

    // Every glyph from first to last, both included; first must not be past last. A mask goes full when the range
    // spans all its 64 bits, as HarfBuzz's add_range.
    void addRange(std::uint16_t first, std::uint16_t last) {
        for (std::size_t index = 0; index < shifts.size(); ++index) {
            const unsigned firstPlace = first >> shifts[index];
            const unsigned lastPlace = last >> shifts[index];
            if (lastPlace - firstPlace >= bitsPerMask - 1) {
                masks[index] = allBits;
                continue;
            }
            for (unsigned place = firstPlace; place <= lastPlace; ++place) {
                masks[index] |= std::uint64_t{1} << (place % bitsPerMask);
            }
        }
    }

    void unite(const GlyphDigest& other) {
        for (std::size_t index = 0; index < shifts.size(); ++index) {
            masks[index] |= other.masks[index];
        }
    }

    // False only when the glyph was never added.
    bool mayHave(std::uint16_t glyph) const {
        for (std::size_t index = 0; index < shifts.size(); ++index) {
            if ((masks[index] & bitOf(glyph, shifts[index])) == 0) {
                return false;
            }
        }
        return true;
    }

    // False only when no glyph was added to both: some mask then shares no bit.
    bool mayIntersect(const GlyphDigest& other) const {
        for (std::size_t index = 0; index < shifts.size(); ++index) {
            if ((masks[index] & other.masks[index]) == 0) {
                return false;
            }
        }
        return true;
    }

private:
    static constexpr unsigned bitsPerMask = 64;
    static constexpr std::uint64_t allBits = ~std::uint64_t{0};
    // HarfBuzz's hb_set_digest_shifts: "No science in these. Intuition and testing only."
    static constexpr std::array<unsigned, 3> shifts{4, 0, 6};

    static std::uint64_t bitOf(std::uint16_t glyph, unsigned shift) {
        return std::uint64_t{1} << ((glyph >> shift) % bitsPerMask);
    }

    std::array<std::uint64_t, 3> masks{};
};

} // namespace text
