#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace text {

/*
 * HarfBuzz's merge forward when a glyph before any kept is left out (delete_glyph and delete_glyphs_inplace in
 * hb-buffer.cc): the next glyph's whole cluster takes the left-out one's, so the run still starts at its first
 * character. Carried to each glyph as it is written rather than changed where it is read, so a substitution pass that
 * is undone leaves its input as it was. Glyphs left out after one kept just go, their characters in the cluster
 * before, as clusters only grow left to right. Glyph is any glyph with a cluster: shaping's records or shaped glyphs.
 */
class ClusterCarry {
public:
    // The glyph at leftOut is left out before any glyph was kept.
    template <typename Glyph>
    void leaveOut(std::span<const Glyph> glyphs, std::size_t leftOut) {
        if (leftOut + 1 >= glyphs.size()) {
            return;
        }
        to = clusterOf(glyphs[leftOut]);
        from = glyphs[leftOut + 1].cluster;
        carrying = true;
    }

    // The cluster the glyph is written with.
    template <typename Glyph>
    std::uint32_t clusterOf(const Glyph& glyph) const {
        return carrying && glyph.cluster == from ? to : glyph.cluster;
    }

private:
    std::uint32_t from = 0;
    std::uint32_t to = 0;
    bool carrying = false;
};

} // namespace text
