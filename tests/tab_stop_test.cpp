#include "test.h"

#include "laid_out_page.h"
#include "layout_dump.h"

#include "layout/fragment.h"

#include <cmath>
#include <string>
#include <vector>

// Tab stops (https://drafts.csswg.org/css-text-3/#white-space-phase-2, docs/research/TAB_STOPS.md): a preserved tab
// shifts the next glyph to the next stop, multiples of tab-size times the block's space from its content edge, the
// next but one when nearer than 0.5ch; it draws nothing. pre is 13 px Ahem: every glyph 13 px, so a stop every
// 8 * 13 = 104 px, 4 * 13 = 52 in a source page, and 0.5ch is 6.5 px.

using test::layoutOf;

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

std::vector<const layout::Fragment*> runsOf(const test::LaidOutPage& page) {
    std::vector<const layout::Fragment*> runs;
    collectRuns(page.viewport, runs);
    return runs;
}

// Where a run's glyph starts in its block, in px: the run's place and the glyph's in it.
double glyphLeft(const layout::Fragment& run, std::size_t glyph) {
    return run.x.toPixels() + run.text->glyphs.at(glyph).x;
}

// Equal within a layout unit, 1/64 px, which a run's place is rounded to.
bool near(double actual, double expected) {
    return std::abs(actual - expected) <= 1.0 / 64;
}

} // namespace

// "a" ends at 13, so the tab reaches the first stop, 104; it adds to the run's width but draws no glyph.
TEST(tabStopShiftsTheNextGlyphToTheNextStop) {
    CHECK_EQUAL(layoutOf(u"<pre>a\tb</pre>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x39
    Block <body> at (8,13) size 784x13
      Block <pre> at (0,0) size 784x13
        Text "a\tb"
          text run at (0,0) width 117: "a\tb"
)"));
    const test::LaidOutPage page(u"<pre>a\tb</pre>");
    const std::vector<const layout::Fragment*> runs = runsOf(page);
    REQUIRE_EQUAL(runs.size(), std::size_t{1});
    REQUIRE_EQUAL(runs[0]->text->glyphs.size(), std::size_t{2});
    CHECK_EQUAL(runs[0]->text->glyphs[1].x, 104.0f);
}

// A tab at a stop goes on to the next, and each tab of a run takes a stop of its own: 0 to 104 to 208.
TEST(tabStopTakesAStopForEachTab) {
    const test::LaidOutPage page(u"<pre>\t\tb\naaaaaaaa\tc</pre>");
    const std::vector<const layout::Fragment*> runs = runsOf(page);
    REQUIRE_EQUAL(runs.size(), std::size_t{2});
    REQUIRE_EQUAL(runs[0]->text->glyphs.size(), std::size_t{1});
    CHECK_EQUAL(runs[0]->text->glyphs[0].x, 208.0f);
    // Eight a's end at the stop at 104 exactly: c goes to 208.
    REQUIRE_EQUAL(runs[1]->text->glyphs.size(), std::size_t{9});
    CHECK_EQUAL(runs[1]->text->glyphs[8].x, 208.0f);
}

// Nearer than 0.5ch, the stop after: seven a's and a small one (13 / 1.2 px) end at 101.83, 2.17 short of 104, so b
// goes to 208; seven a's alone end 13 short, so c takes 104.
TEST(tabStopSkipsAStopNearerThanHalfACh) {
    const test::LaidOutPage page(u"<pre>aaaaaaa<small>a</small>\tb\naaaaaaa\tc</pre>");
    const std::vector<const layout::Fragment*> runs = runsOf(page);
    REQUIRE_EQUAL(runs.size(), std::size_t{4});
    const layout::Fragment& tabAndB = *runs[2];
    REQUIRE_EQUAL(tabAndB.text->glyphs.size(), std::size_t{1});
    CHECK(near(glyphLeft(tabAndB, 0), 208));
    const layout::Fragment& secondLine = *runs[3];
    REQUIRE_EQUAL(secondLine.text->glyphs.size(), std::size_t{8});
    CHECK_EQUAL(secondLine.text->glyphs[7].x, 104.0f);
}

// A tab in an element of its own counts from the block's edge, and so does each line: runs placed after it.
TEST(tabStopCountsFromTheBlocksEdgeAcrossElements) {
    CHECK_EQUAL(layoutOf(u"<pre>a<b>\t</b>c\n\td</pre>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x52
    Block <body> at (8,13) size 784x26
      Block <pre> at (0,0) size 784x26
        Text "a"
          text run at (0,0) width 13: "a"
        Inline <b>
          Text "\t"
            text run at (13,0) width 91: "\t"
        Text "c\n\td"
          text run at (104,0) width 13: "c"
          text run at (0,13) width 117: "\td"
)"));
}

// The tab size is the block's space, not the tab's own font's: in small text (10.83 px a glyph) b still goes to 104.
TEST(tabStopTakesTheBlocksSpace) {
    const test::LaidOutPage page(u"<pre><small>\tb</small></pre>");
    const std::vector<const layout::Fragment*> runs = runsOf(page);
    REQUIRE_EQUAL(runs.size(), std::size_t{1});
    REQUIRE_EQUAL(runs[0]->text->glyphs.size(), std::size_t{1});
    CHECK_EQUAL(runs[0]->text->glyphs[0].x, 104.0f);
}

// A source page's pre has tab-size 4: stops every 52 px.
TEST(tabStopIsFourSpacesInASourcePage) {
    const test::LaidOutPage page(test::Source{u"a\tb\tc"});
    const std::vector<const layout::Fragment*> runs = runsOf(page);
    REQUIRE_EQUAL(runs.size(), std::size_t{1});
    REQUIRE_EQUAL(runs[0]->text->glyphs.size(), std::size_t{3});
    CHECK_EQUAL(runs[0]->text->glyphs[1].x, 52.0f);
    CHECK_EQUAL(runs[0]->text->glyphs[2].x, 104.0f);
}
