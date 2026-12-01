#include "test.h"

#include "laid_out_page.h"

#include "base/pixel_buffer.h"
#include "css/computed_style.h"
#include "css/system_colors.h"
#include "layout/box.h"
#include "layout/font_cache.h"
#include "layout/fragment.h"
#include "layout/layout_unit.h"
#include "paint/display_list.h"

#include <cstdint>
#include <utility>
#include <vector>

// The display list (docs/research/FIRST_LAYOUT.md): CSS 2.1 Appendix E's order, text runs in page coordinates, faces by
// id, glyphs in a buffer of their own. Pages in Ahem, whose numbers are worked out by hand: at 16 px each character
// 16 px wide, its baseline 13 px below its line's top.

namespace {

using layout::LayoutUnit;

constexpr layout::FaceKey regular{.family = css::GenericFamily::serif, .bold = false, .italic = false};
constexpr layout::FaceKey bold{.family = css::GenericFamily::serif, .bold = true, .italic = false};

// A fragment at (x, y) in its parent holding children.
layout::Fragment placed(int x, int y, std::vector<layout::Fragment> children) {
    return {.x = LayoutUnit::fromInt(x), .y = LayoutUnit::fromInt(y), .children = std::move(children)};
}

// A text run's fragment at (x, y) in its parent, of one glyph in face at 16 px, its text box's style given.
layout::Fragment textRun(const layout::Box& box, const text::LoadedFace* face, int x, int y) {
    return {.box = &box,
            .x = LayoutUnit::fromInt(x),
            .y = LayoutUnit::fromInt(y),
            .text = layout::TextRun{.face = face,
                                    .pixelSize = 16,
                                    .baseline = LayoutUnit::fromInt(13),
                                    .characters = u"a",
                                    .glyphs = {{.glyph = 7, .x = 0, .y = 0}}}};
}

} // namespace

// The canvas is Canvas in the page's scheme: light, white, for a page that declares none, whatever the user prefers.
TEST(displayListPaintsTheCanvasInThePagesScheme) {
    const test::LaidOutPage page(u"");
    const paint::DisplayList list = paint::recordDisplayList(page.viewport);
    CHECK_EQUAL(list.canvas, css::canvasColor(css::ColorScheme::light));
    CHECK(list.glyphRuns.empty());
    CHECK(list.glyphs.empty());
}

// A page in the dark scheme, as one supporting it is for a user who prefers it, has the dark Canvas, #121212.
TEST(displayListPaintsADarkPagesCanvasDark) {
    const test::LaidOutPage page(u"");
    CHECK_EQUAL(paint::recordDisplayList(page.viewport, css::ColorScheme::dark).canvas, base::rgb(0x12, 0x12, 0x12));
}

// Text runs in tree order (Appendix E step 7), each at its line's left and baseline on the page: p's runs at body's
// (8, 16), b's after "a "; blockquote's 40 px in, below p and their collapsed 16 px margins.
TEST(displayListPlacesTextRunsOnThePage) {
    const test::LaidOutPage page(u"<p>a <b>b</b></p><blockquote>c</blockquote>");
    const paint::DisplayList list = paint::recordDisplayList(page.viewport);
    REQUIRE_EQUAL(list.glyphRuns.size(), std::size_t{3});
    const paint::GlyphRun& first = list.glyphRuns[0];
    CHECK(first.x == LayoutUnit::fromInt(8));
    CHECK(first.baseline == LayoutUnit::fromInt(29));
    const paint::GlyphRun& second = list.glyphRuns[1];
    CHECK(second.x == LayoutUnit::fromInt(40));
    CHECK(second.baseline == LayoutUnit::fromInt(29));
    const paint::GlyphRun& third = list.glyphRuns[2];
    CHECK(third.x == LayoutUnit::fromInt(48));
    CHECK(third.baseline == LayoutUnit::fromInt(61));
}

// Each run names its face by id, its size and colour from its text's style: b's bold face, h1's 32 px, CanvasText.
TEST(displayListGivesEachRunItsFaceSizeAndColour) {
    test::LaidOutPage page(u"<p>a <b>b</b></p><h1>c</h1>");
    const paint::DisplayList list = paint::recordDisplayList(page.viewport);
    REQUIRE_EQUAL(list.glyphRuns.size(), std::size_t{3});
    CHECK_EQUAL(list.glyphRuns[0].face, page.fonts.face(regular)->drawn().id);
    CHECK_EQUAL(list.glyphRuns[1].face, page.fonts.face(bold)->drawn().id);
    CHECK(list.glyphRuns[0].face != list.glyphRuns[1].face);
    CHECK_EQUAL(list.glyphRuns[0].pixelSize, 16.0f);
    CHECK_EQUAL(list.glyphRuns[2].pixelSize, 32.0f);
    for (const paint::GlyphRun& run : list.glyphRuns) {
        CHECK_EQUAL(run.color, css::canvasTextColor(css::ColorScheme::light));
    }
}

// The glyphs in one buffer, each run's from its first: "a " two, "b" one, "c" one, each placed from its run's left.
TEST(displayListKeepsGlyphsInABufferOfTheirOwn) {
    const test::LaidOutPage page(u"<p>a <b>b</b></p><p>c</p>");
    const paint::DisplayList list = paint::recordDisplayList(page.viewport);
    REQUIRE_EQUAL(list.glyphRuns.size(), std::size_t{3});
    REQUIRE_EQUAL(list.glyphs.size(), std::size_t{4});
    CHECK_EQUAL(list.glyphRuns[0].firstGlyph, std::uint32_t{0});
    CHECK_EQUAL(list.glyphRuns[0].glyphCount, std::uint32_t{2});
    CHECK_EQUAL(list.glyphRuns[1].firstGlyph, std::uint32_t{2});
    CHECK_EQUAL(list.glyphRuns[1].glyphCount, std::uint32_t{1});
    CHECK_EQUAL(list.glyphRuns[2].firstGlyph, std::uint32_t{3});
    CHECK_EQUAL(list.glyphRuns[2].glyphCount, std::uint32_t{1});
    CHECK_EQUAL(list.glyphs[1].x, 16.0f);
    CHECK_EQUAL(list.glyphs[2].x, 0.0f);
    CHECK_EQUAL(list.glyphs[3].x, 0.0f);
    CHECK(list.glyphs[2].glyph != list.glyphs[0].glyph);
    CHECK(list.glyphs[3].glyph != list.glyphs[2].glyph);
}

// Fragments made by hand: a run's place adds up every fragment above it, its colour is its style's (no page can set
// one before the CSS parser), and a run with no face draws nothing.
TEST(displayListAddsUpPlacesTakesColoursAndSkipsFacelessRuns) {
    test::LaidOutPage page(u"");
    const text::LoadedFace* face = page.fonts.face(regular);
    REQUIRE(face != nullptr);
    const css::InheritedStyle inherited{.color = base::rgb(1, 2, 3)};
    const css::BoxStyle boxStyle;
    const css::ComputedStyle style{.inherited = &inherited, .box = &boxStyle};
    const layout::Box box{.kind = layout::BoxKind::text, .style = &style};
    const layout::Fragment viewport =
        placed(0, 0, {placed(10, 20, {placed(5, 7, {textRun(box, nullptr, 0, 0), textRun(box, face, 3, 0)})})});
    const paint::DisplayList list = paint::recordDisplayList(viewport);
    REQUIRE_EQUAL(list.glyphRuns.size(), std::size_t{1});
    CHECK(list.glyphRuns[0].x == LayoutUnit::fromInt(18));
    CHECK(list.glyphRuns[0].baseline == LayoutUnit::fromInt(40));
    CHECK_EQUAL(list.glyphRuns[0].color, base::rgb(1, 2, 3));
    CHECK_EQUAL(list.glyphRuns[0].firstGlyph, std::uint32_t{0});
    REQUIRE_EQUAL(list.glyphs.size(), std::size_t{1});
    CHECK_EQUAL(list.glyphs[0].glyph, std::uint16_t{7});
}

// The rows a run's ink may cover: Ahem's box (800 up, 200 down of 1000) at 16 px is 12.8 and 3.2 px, rounded out to 13
// and 4 about the baseline at row 29, a row more each side: rows 15 to 33.
TEST(displayListGivesEachRunItsInkRows) {
    const test::LaidOutPage page(u"<p>X</p>");
    const paint::DisplayList list = paint::recordDisplayList(page.viewport);
    REQUIRE_EQUAL(list.glyphRuns.size(), std::size_t{1});
    CHECK_EQUAL(list.glyphRuns[0].inkTop, 15);
    CHECK_EQUAL(list.glyphRuns[0].inkBottom, 34);
    CHECK_EQUAL(list.tallestRun, std::int64_t{19});
}

// Glyphs moved up or down widen the rows by their furthest offsets: 5 up and 7 down about the baseline at 40.
TEST(displayListWidensInkRowsByGlyphOffsets) {
    test::LaidOutPage page(u"");
    const css::InheritedStyle inherited;
    const css::BoxStyle boxStyle;
    const css::ComputedStyle style{.inherited = &inherited, .box = &boxStyle};
    const layout::Box box{.kind = layout::BoxKind::text, .style = &style};
    layout::Fragment run = textRun(box, page.fonts.face(regular), 0, 27);
    run.text->glyphs = {{.glyph = 7, .x = 0, .y = -5}, {.glyph = 7, .x = 16, .y = 7}};
    const paint::DisplayList list = paint::recordDisplayList(placed(0, 0, {std::move(run)}));
    REQUIRE_EQUAL(list.glyphRuns.size(), std::size_t{1});
    CHECK_EQUAL(list.glyphRuns[0].inkTop, 40 - 5 - 13 - 1);
    CHECK_EQUAL(list.glyphRuns[0].inkBottom, 40 + 7 + 4 + 1);
}

// The runs whose ink crosses a band of rows, found by top edge and returned in paint order, whatever order their tops
// are in: a tall run starting above the band is found, one ending where the band starts is not.
TEST(displayListFindsTheRunsCrossingRows) {
    paint::DisplayList list;
    for (const auto& [top, bottom] : std::vector<std::pair<int, int>>{{50, 60}, {0, 100}, {10, 20}, {10, 15}}) {
        list.glyphRuns.push_back({.inkTop = top, .inkBottom = bottom});
    }
    paint::indexGlyphRuns(list);
    CHECK_EQUAL(list.tallestRun, std::int64_t{100});
    using Found = std::vector<std::uint32_t>;
    CHECK(paint::glyphRunsCrossing(list, 55, 56) == (Found{0, 1}));
    CHECK(paint::glyphRunsCrossing(list, 12, 13) == (Found{1, 2, 3}));
    CHECK(paint::glyphRunsCrossing(list, 16, 17) == (Found{1, 2}));
    CHECK(paint::glyphRunsCrossing(list, 60, 70) == (Found{1}));
    CHECK(paint::glyphRunsCrossing(list, 0, 1) == (Found{1}));
    CHECK(paint::glyphRunsCrossing(list, 0, 200) == (Found{0, 1, 2, 3}));
    CHECK(paint::glyphRunsCrossing(list, 100, 200).empty());
    CHECK(paint::glyphRunsCrossing(list, -5, 0).empty());
    CHECK(paint::glyphRunsCrossing(paint::DisplayList{}, 0, 100).empty());
}
