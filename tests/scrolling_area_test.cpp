#include "test.h"

#include "laid_out_page.h"

#include "layout/layout_unit.h"
#include "layout/scrolling_area.h"

#include <string>
#include <string_view>

// The viewport's scrolling area (https://drafts.csswg.org/cssom-view/#scrolling-area, docs/research/SCROLLING.md),
// each size worked out by hand with Ahem, whose characters are as wide as the font size and lines as tall.

namespace {

using layout::LayoutUnit;

layout::ScrollingArea areaOf(std::u16string_view markup, int width = 800, int height = 600) {
    const test::LaidOutPage page(markup, width, height);
    return layout::scrollingArea(page.viewport);
}

// count paragraphs of one X each.
std::u16string paragraphs(int count) {
    std::u16string markup;
    for (int index = 0; index < count; ++index) {
        markup += u"<p>X</p>";
    }
    return markup;
}

} // namespace

// A page shorter and narrower than the viewport scrolls nowhere: the area is the initial containing block.
TEST(scrollingAreaIsAtLeastTheViewport) {
    const layout::ScrollingArea area = areaOf(u"<p>X</p>");
    CHECK(area.width == LayoutUnit::fromInt(800));
    CHECK(area.height == LayoutUnit::fromInt(600));
}

// 40 paragraphs, each 16 px with 16 px between (their margins collapsed), the first's top at 16 (body's 8 collapsed
// into its 16): the last ends at 32 × 40 = 1280, and its bottom margin, collapsed with body's, ends the root at 1296.
TEST(scrollingAreaReachesTheRootsBottom) {
    const layout::ScrollingArea area = areaOf(paragraphs(40));
    CHECK(area.width == LayoutUnit::fromInt(800));
    CHECK(area.height == LayoutUnit::fromInt(1296));
}

// A pre's line of 100 Ahem characters at monospace's 13 px is 1300 px wide from body's 8: its run reaches 1308 though
// every box stays the viewport's width (Overflow 3's line boxes).
TEST(scrollingAreaWidensForALongLine) {
    const layout::ScrollingArea area = areaOf(u"<pre>" + std::u16string(100, u'X') + u"</pre>");
    CHECK(area.width == LayoutUnit::fromInt(1308));
    CHECK(area.height == LayoutUnit::fromInt(600));
}

// A run's place adds up its ancestors' offsets: the same line below 40 paragraphs starts at 1280 + 16 (the last p's
// margin, larger than pre's 13 it collapses with), ends at 1309, and pre's 13 px margin ends the root at 1322.
TEST(scrollingAreaPlacesRunsByTheirAncestors) {
    const layout::ScrollingArea area = areaOf(paragraphs(40) + u"<pre>" + std::u16string(100, u'X') + u"</pre>");
    CHECK(area.width == LayoutUnit::fromInt(1308));
    CHECK(area.height == LayoutUnit::fromInt(1322));
}
