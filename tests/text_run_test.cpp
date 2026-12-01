#include "test.h"

#include "ahem_font_files.h"

#include "css/style_resolver.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "layout/block_layout.h"
#include "layout/box_tree.h"
#include "layout/font_cache.h"

#include <vector>

// What a text run holds for painting: its face, size, baseline and each glyph's place (docs/research/FIRST_LAYOUT.md).

namespace {

// The text runs of the fragments below fragment, in order.
void collectRuns(const layout::Fragment& fragment, std::vector<const layout::Fragment*>& runs) {
    if (fragment.text) {
        runs.push_back(&fragment);
    }
    for (const layout::Fragment& child : fragment.children) {
        collectRuns(child, runs);
    }
}

} // namespace

// Ahem at 16 and 32 px: glyphs 1 em apart from the run's left, on a baseline 13 and 26 px below its top.
TEST(textRunPlacesEachGlyph) {
    dom::Document document;
    html::parseDocument(u"<p>ab</p><h1>c d</h1>", document, false);
    css::StyleSettings settings;
    css::StyleResolver resolver(settings);
    const layout::BoxTree tree(document, resolver);
    test::AhemFontFiles files;
    layout::FontCache fonts(files);
    const layout::Fragment viewport =
        layout::layoutDocument(tree, layout::LayoutUnit::fromInt(800), layout::LayoutUnit::fromInt(600), fonts);
    std::vector<const layout::Fragment*> runs;
    collectRuns(viewport, runs);
    REQUIRE_EQUAL(runs.size(), std::size_t{2});
    const layout::TextRun& paragraph = *runs[0]->text;
    CHECK(paragraph.face != nullptr);
    CHECK_EQUAL(paragraph.pixelSize, 16.0f);
    CHECK(paragraph.baseline == layout::LayoutUnit::fromInt(13));
    REQUIRE_EQUAL(paragraph.glyphs.size(), std::size_t{2});
    CHECK_EQUAL(paragraph.glyphs[0].x, 0.0f);
    CHECK_EQUAL(paragraph.glyphs[1].x, 16.0f);
    CHECK_EQUAL(paragraph.glyphs[1].y, 0.0f);
    const layout::TextRun& heading = *runs[1]->text;
    CHECK_EQUAL(heading.pixelSize, 32.0f);
    CHECK(heading.baseline == layout::LayoutUnit::fromInt(26));
    REQUIRE_EQUAL(heading.glyphs.size(), std::size_t{3});
    CHECK_EQUAL(heading.glyphs[2].x, 64.0f);
    CHECK(heading.glyphs[0].glyph != heading.glyphs[1].glyph);
}
