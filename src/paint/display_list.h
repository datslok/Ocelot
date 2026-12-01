#pragma once

#include "base/pixel_buffer.h"
#include "layout/fragment.h"
#include "layout/layout_unit.h"
#include "text/glyph_cache.h"

#include <cstdint>
#include <vector>

// What a page paints, as plain commands (docs/research/FIRST_LAYOUT.md): values only, a face named by its id, so a
// list can later cross to another process as a message (CLAUDE.md rule 9).
namespace paint {

// A run of glyphs on a baseline: its left and baseline in page coordinates, its face, size and colour, and its glyphs,
// the list's glyphs from firstGlyph, each placed from the run's left and baseline.
struct GlyphRun {
    layout::LayoutUnit x = {};
    layout::LayoutUnit baseline = {};
    text::FaceId face = 0;
    float pixelSize = 0;
    base::Pixel color = 0;
    std::uint32_t firstGlyph = 0;
    std::uint32_t glyphCount = 0;
};

/*
 * A page's painting, recorded once in page coordinates so a scroll never records again: the canvas colour under
 * everything, then the commands in paint order. Glyph runs are the only commands until something has a background;
 * fill rects join them then, in one list. The glyphs sit in a buffer of their own, as Ladybird's, so a run holds no
 * pointer.
 */
struct DisplayList {
    base::Pixel canvas = 0;
    std::vector<GlyphRun> glyphRuns = {};
    std::vector<layout::PlacedGlyph> glyphs = {};
};

/*
 * The viewport's fragments painted in CSS 2.1 Appendix E's order (https://www.w3.org/TR/CSS2/zindex.html) for normal
 * flow without positioning: step 4's block backgrounds (none yet: nothing has one before the CSS parser), then step
 * 7's inline content, text runs in tree order. The canvas is CSS Color Adjust's Canvas in the page's scheme. A run
 * whose text has no face draws nothing and is left out. Recursive, a level a fragment, as layout. Cost: O(fragments
 * + glyphs), 28 B a run and 12 B a glyph.
 */
DisplayList recordDisplayList(const layout::Fragment& viewport);

} // namespace paint
