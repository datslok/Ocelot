#include "paint/display_list.h"

#include "css/computed_style.h"
#include "css/system_colors.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace paint {

namespace {

std::int32_t clampedToInt(double value) {
    return static_cast<std::int32_t>(
        std::clamp<double>(value, std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()));
}

// The page rows a run's ink may cover: the face's box around every glyph (head's yMin and yMax) scaled, below the
// baseline as paint snaps it, moved by the glyphs' furthest offsets up and down, a row more each side for rounding.
// A font whose box lies only misdraws its own text on a partial repaint; it cannot reach memory.
void setInkRows(GlyphRun& run, const layout::TextRun& text) {
    const text::Head& head = text.face->font().head;
    const double scale = static_cast<double>(text.pixelSize) / text.face->unitsPerEm();
    float highest = 0;
    float lowest = 0;
    for (const layout::PlacedGlyph& glyph : text.glyphs) {
        highest = std::min(highest, glyph.y);
        lowest = std::max(lowest, glyph.y);
    }
    const double baseline = run.baseline.round();
    run.inkTop = clampedToInt(baseline + std::floor(highest) - std::ceil(head.yMax * scale) - 1);
    run.inkBottom = clampedToInt(baseline + std::ceil(lowest) + std::ceil(-head.yMin * scale) + 1);
}

// https://www.w3.org/TR/CSS2/zindex.html step 7, the text of each line box: for each run below fragment in
// tree order; left and top are where fragment's parent sits on the page.
void recordText(const layout::Fragment& fragment, layout::LayoutUnit left, layout::LayoutUnit top, DisplayList& list) {
    const layout::LayoutUnit x = left + fragment.x;
    const layout::LayoutUnit y = top + fragment.y;
    if (fragment.text && fragment.text->face != nullptr) {
        const layout::TextRun& text = *fragment.text;
        GlyphRun run{
            .x = x,
            .baseline = y + text.baseline,
            .face = text.face->drawn().id,
            .pixelSize = text.pixelSize,
            .color = fragment.box->style->inherited->color,
            .firstGlyph = static_cast<std::uint32_t>(list.glyphs.size()),
            .glyphCount = static_cast<std::uint32_t>(text.glyphs.size()),
        };
        setInkRows(run, text);
        list.glyphRuns.push_back(run);
        list.glyphs.insert(list.glyphs.end(), text.glyphs.begin(), text.glyphs.end());
    }
    for (const layout::Fragment& child : fragment.children) {
        recordText(child, x, y, list);
    }
}

} // namespace

DisplayList recordDisplayList(const layout::Fragment& viewport, css::ColorScheme scheme) {
    DisplayList list{.canvas = css::canvasColor(scheme)};
    recordText(viewport, layout::LayoutUnit(), layout::LayoutUnit(), list);
    indexGlyphRuns(list);
    return list;
}

void indexGlyphRuns(DisplayList& list) {
    list.runsByTop.resize(list.glyphRuns.size());
    list.tallestRun = 0;
    for (std::uint32_t index = 0; index < list.glyphRuns.size(); ++index) {
        list.runsByTop[index] = index;
        const GlyphRun& run = list.glyphRuns[index];
        list.tallestRun = std::max(list.tallestRun, std::int64_t{run.inkBottom} - run.inkTop);
    }
    // Stable, so runs starting on one row keep paint order, the same on every run (rule 10).
    std::ranges::stable_sort(list.runsByTop, {}, [&](std::uint32_t index) { return list.glyphRuns[index].inkTop; });
}

std::vector<std::uint32_t> glyphRunsCrossing(const DisplayList& list, std::int64_t top, std::int64_t bottom) {
    const auto topOf = [&](std::uint32_t index) { return std::int64_t{list.glyphRuns[index].inkTop}; };
    const auto first = std::ranges::lower_bound(list.runsByTop, top - list.tallestRun, {}, topOf);
    const auto end = std::ranges::lower_bound(list.runsByTop, bottom, {}, topOf);
    std::vector<std::uint32_t> found;
    for (auto at = first; at < end; ++at) {
        if (list.glyphRuns[*at].inkBottom > top) {
            found.push_back(*at);
        }
    }
    std::ranges::sort(found);
    return found;
}

} // namespace paint
