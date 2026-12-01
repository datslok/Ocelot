#include "paint/display_list.h"

#include "css/computed_style.h"
#include "css/system_colors.h"

namespace paint {

namespace {

// https://www.w3.org/TR/CSS2/zindex.html step 7, the text of each line box: for each run below fragment in
// tree order; left and top are where fragment's parent sits on the page.
void recordText(const layout::Fragment& fragment, layout::LayoutUnit left, layout::LayoutUnit top, DisplayList& list) {
    const layout::LayoutUnit x = left + fragment.x;
    const layout::LayoutUnit y = top + fragment.y;
    if (fragment.text && fragment.text->face != nullptr) {
        const layout::TextRun& run = *fragment.text;
        list.glyphRuns.push_back({
            .x = x,
            .baseline = y + run.baseline,
            .face = run.face->drawn().id,
            .pixelSize = run.pixelSize,
            .color = fragment.box->style->inherited->color,
            .firstGlyph = static_cast<std::uint32_t>(list.glyphs.size()),
            .glyphCount = static_cast<std::uint32_t>(run.glyphs.size()),
        });
        list.glyphs.insert(list.glyphs.end(), run.glyphs.begin(), run.glyphs.end());
    }
    for (const layout::Fragment& child : fragment.children) {
        recordText(child, x, y, list);
    }
}

} // namespace

DisplayList recordDisplayList(const layout::Fragment& viewport) {
    DisplayList list{.canvas = css::canvasColor(css::pageColorScheme)};
    recordText(viewport, layout::LayoutUnit(), layout::LayoutUnit(), list);
    return list;
}

} // namespace paint
