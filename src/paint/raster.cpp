#include "paint/raster.h"

#include "text/draw_text.h"

#include <cmath>
#include <cstdint>

namespace paint {

namespace {

void drawRun(const DisplayList& list, const GlyphRun& run, PageOrigin origin, base::Rect clip,
             base::PixelBuffer& buffer, const GlyphDrawing& drawing) {
    const text::LoadedFace* face = drawing.fonts.faceWithId(run.face);
    if (face == nullptr) {
        return;
    }
    const text::DrawnFace drawn = face->drawn();
    const text::TextStyle style{.pixelSize = run.pixelSize, .color = run.color};
    const text::GammaTable& table = drawing.gamma.tableFor(run.color);
    const double left = run.x.toPixels() - origin.x;
    const std::int64_t baseline = std::int64_t{run.baseline.round()} - origin.y;
    for (std::uint32_t index = 0; index < run.glyphCount; ++index) {
        const layout::PlacedGlyph& glyph = list.glyphs[run.firstGlyph + index];
        const std::int64_t y = baseline + std::llround(glyph.y);
        // Rows past the int range lie off any buffer: skipped, not wrapped onto it.
        if (y < INT32_MIN || y > INT32_MAX) {
            continue;
        }
        const text::GlyphPen pen{.quarterX = std::llround((left + glyph.x) * 4), .y = static_cast<std::int32_t>(y)};
        text::drawGlyph(buffer, glyph.glyph, pen, drawn, style, drawing.cache, table, clip);
    }
}

} // namespace

void rasterize(const DisplayList& list, PageOrigin origin, base::Rect damage, base::PixelBuffer& buffer,
               const GlyphDrawing& drawing) {
    const base::Rect clip = base::intersection(damage, buffer.bounds());
    if (clip.isEmpty()) {
        return;
    }
    buffer.fill(clip, list.canvas);
    const std::int64_t top = std::int64_t{clip.y} + origin.y;
    for (const std::uint32_t index : glyphRunsCrossing(list, top, top + clip.height)) {
        drawRun(list, list.glyphRuns[index], origin, clip, buffer, drawing);
    }
}

} // namespace paint
