#pragma once

#include "base/pixel_buffer.h"
#include "base/rect.h"
#include "layout/font_cache.h"
#include "paint/display_list.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"

// Drawing a display list into pixels on the CPU (docs/research/FIRST_LAYOUT.md); the GPU's comes in phase 8.
namespace paint {

// What drawing glyphs takes: the faces the list names by id, their masks and the text's gamma. They must outlive it.
struct GlyphDrawing {
    const layout::FontCache& fonts;
    text::GlyphCache& cache;
    const text::MaskGamma& gamma;
};

// The page point at the buffer's top-left: where it is scrolled to.
struct PageOrigin {
    int x = 0;
    int y = 0;

    bool operator==(const PageOrigin&) const = default;
};

/*
 * The damaged rect of the buffer painted anew from the list, nothing outside it changed: cleared to the canvas, then
 * the runs crossing its rows drawn in paint order, each glyph at its place on the page less the origin, across at a
 * quarter pixel, down at the whole pixel its baseline snaps to (LayoutUnit::round, as Blink snaps paint offsets),
 * clipped to the rect. A run whose face is gone draws nothing. Cost: the rect's pixels and the runs crossing its rows,
 * not the page's length.
 */
void rasterize(const DisplayList& list, PageOrigin origin, base::Rect damage, base::PixelBuffer& buffer,
               const GlyphDrawing& drawing);

} // namespace paint
