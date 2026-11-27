#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace text {

// A glyph left out before any kept, as HarfBuzz merges forward (delete_glyph and delete_glyphs_inplace in
// hb-buffer.cc): the next glyph's whole cluster takes its cluster, so the run still starts at its first character.
// Glyph is any glyph with a cluster: shaping's records, or the shaped glyphs.
template <typename Glyph>
void giveClusterForward(std::span<Glyph> glyphs, std::size_t leftOut) {
    const std::size_t next = leftOut + 1;
    if (next >= glyphs.size()) {
        return;
    }
    const std::uint32_t nextCluster = glyphs[next].cluster;
    for (std::size_t index = next; index < glyphs.size() && glyphs[index].cluster == nextCluster; ++index) {
        glyphs[index].cluster = glyphs[leftOut].cluster;
    }
}

} // namespace text
