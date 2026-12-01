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
