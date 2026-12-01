#include "test.h"

#include "css/style_resolver.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "layout/block_layout.h"
#include "layout/box_tree.h"
#include "layout/box_tree_printer.h"
#include "layout/layout_unit.h"
#include "layout/margin_strut.h"

#include <limits>
#include <string>
#include <string_view>

// Block layout in normal flow (https://www.w3.org/TR/CSS2/visudet.html, #collapsing-margins;
// docs/research/FIRST_LAYOUT.md): widths, auto heights and collapsed margins, each expected number worked out by hand.
// Blocks of inline content are 0 px tall until lines are laid out (substep 4).

namespace {

using layout::LayoutUnit;

// The page laid out in a viewport and printed with each box's place and size.
std::string layoutOf(std::u16string_view markup, int width = 800, int height = 600) {
    dom::Document document;
    html::parseDocument(markup, document, false);
    css::StyleSettings settings;
    css::StyleResolver resolver(settings);
    const layout::BoxTree tree(document, resolver);
    const layout::Fragment viewport =
        layout::layoutDocument(tree, LayoutUnit::fromInt(width), LayoutUnit::fromInt(height));
    return layout::printBoxTree(tree, &viewport);
}

} // namespace

// 1/64 px, as Blink's LayoutUnit and Ladybird's CSSPixels; from a float truncated toward zero, as Blink's.
TEST(layoutUnitHoldsSixtyFourthsOfAPixel) {
    CHECK_EQUAL(LayoutUnit::fromPixels(21.44f).raw(), 1372);
    CHECK_EQUAL(LayoutUnit::fromPixels(-0.01f).raw(), 0);
    CHECK_EQUAL(LayoutUnit::fromInt(3).raw(), 192);
    CHECK_EQUAL((LayoutUnit::fromInt(2) - LayoutUnit::fromInt(5)).raw(), -192);
    CHECK_EQUAL(layout::toString(LayoutUnit::fromPixels(21.44f)), std::string("21.4375"));
    CHECK_EQUAL(layout::toString(LayoutUnit::fromPixels(-1.5f)), std::string("-1.5"));
    CHECK_EQUAL(layout::toString(LayoutUnit::fromRaw(1)), std::string("0.015625"));
    CHECK_EQUAL(layout::toString(LayoutUnit()), std::string("0"));
}

// Saturating, as Blink's: a page cannot overflow it into a wrong sign. NaN is 0.
TEST(layoutUnitSaturates) {
    const LayoutUnit big = LayoutUnit::fromRaw(std::numeric_limits<std::int32_t>::max());
    const LayoutUnit small = LayoutUnit::fromRaw(std::numeric_limits<std::int32_t>::min());
    CHECK(big + big == big);
    CHECK(small + small == small);
    CHECK(small - big == small);
    CHECK(LayoutUnit::fromPixels(1e30f) == big);
    CHECK(LayoutUnit::fromPixels(-1e30f) == small);
    CHECK(LayoutUnit::fromPixels(std::numeric_limits<float>::quiet_NaN()) == LayoutUnit());
    CHECK(LayoutUnit::fromInt(std::numeric_limits<int>::max()) == big);
}

// https://www.w3.org/TR/CSS2/box.html#collapsing-margins: the largest positive plus the most negative, Chromium's
// block_layout.md example.
TEST(marginStrutAddsTheLargestPositiveAndTheMostNegative) {
    layout::MarginStrut strut;
    for (const int margin : {3, 7, -5, 11, -13}) {
        strut.append(LayoutUnit::fromInt(margin));
    }
    CHECK(strut.sum() == LayoutUnit::fromInt(-2));
    layout::MarginStrut other;
    other.append(LayoutUnit::fromInt(20));
    strut.append(other);
    CHECK(strut.sum() == LayoutUnit::fromInt(7));
    CHECK(layout::MarginStrut().sum() == LayoutUnit());
}

// An empty body's 8 px margins adjoin through it and collapse to one (§8.3.1); the root's margins never collapse, so
// html holds it. The body's top border edge is where it would be with a bottom border: below its top margin.
TEST(blockLayoutCollapsesAnEmptyBodysMargins) {
    CHECK_EQUAL(layoutOf(u""), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x8
    Block <body> at (8,8) size 784x0
)"));
}

// Siblings' 16 px margins collapse to 16; the first p's top margin collapses through body's top with body's 8 into
// 16, and the last p's bottom with body's bottom: body sits at 16, html is 16 + 16 + 16.
TEST(blockLayoutCollapsesSiblingAndParentMargins) {
    CHECK_EQUAL(layoutOf(u"<p>a</p><p>b</p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x48
    Block <body> at (8,16) size 784x16
      Block <p> at (0,0) size 784x0
        Text "a"
      Block <p> at (0,16) size 784x0
        Text "b"
)"));
}

// An empty div between two paragraphs collapses through: its margins join theirs, one 16 px gap.
TEST(blockLayoutCollapsesThroughAnEmptyBlock) {
    CHECK_EQUAL(layoutOf(u"<p>a</p><div></div><p>b</p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x48
    Block <body> at (8,16) size 784x16
      Block <p> at (0,0) size 784x0
        Text "a"
      Block <div> at (0,16) size 784x0
      Block <p> at (0,16) size 784x0
        Text "b"
)"));
}

// A cell's 1 px padding keeps the paragraph's margins inside it: 1 + 16 + 0 + 16 + 1. Its width is the row's less the
// padding on each side.
TEST(blockLayoutKeepsMarginsInsidePadding) {
    CHECK_EQUAL(layoutOf(u"<table><tr><td><p>x</p></td></tr></table>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x50
    Block <body> at (8,8) size 784x34
      Block <table> at (0,0) size 784x34
        Block <tbody> at (0,0) size 784x34
          Block <tr> at (0,0) size 784x34
            Block <td> at (0,0) size 784x34
              Block <p> at (1,17) size 782x0
                Text "x"
)"));
}

// h1's 0.67em of 32 px, 21.44 px, is 21.4375 in 1/64 px; it collapses with body's 8 at body's top.
TEST(blockLayoutPrintsFractionsExactly) {
    CHECK_EQUAL(layoutOf(u"<h1>a</h1>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x42.875
    Block <body> at (8,21.4375) size 784x0
      Block <h1> at (0,0) size 784x0
        Text "a"
)"));
}

// §10.3.3: an auto width is what the margins leave; below 0 it is 0, the right margin over-constrained.
TEST(blockLayoutGivesAutoWidthsWhatTheMarginsLeave) {
    CHECK_EQUAL(layoutOf(u"<blockquote>q</blockquote>", 100), std::string(R"(Viewport at (0,0) size 100x600
  Block <html> at (0,0) size 100x32
    Block <body> at (8,16) size 84x0
      Block <blockquote> at (40,0) size 4x0
        Text "q"
)"));
    CHECK_EQUAL(layoutOf(u"<blockquote>q</blockquote>", 50), std::string(R"(Viewport at (0,0) size 50x600
  Block <html> at (0,0) size 50x32
    Block <body> at (8,16) size 34x0
      Block <blockquote> at (40,0) size 0x0
        Text "q"
)"));
}

// Inline boxes have no place of their own until lines: printed without one.
TEST(blockLayoutLeavesInlineContentUnplacedForNow) {
    CHECK_EQUAL(layoutOf(u"<p>a <b>b</b></p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x32
    Block <body> at (8,16) size 784x0
      Block <p> at (0,0) size 784x0
        Text "a "
        Inline <b>
          Text "b"
)"));
}

// Margins are collapsed pair by pair: h1's 21.4375 px bottom with the first p's 16, then that p's 16 with the next
// p's 16, not h1's again.
TEST(blockLayoutCollapsesEachPairOfMarginsAlone) {
    CHECK_EQUAL(layoutOf(u"<h1>a</h1><p>b</p><p>c</p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x74.875
    Block <body> at (8,21.4375) size 784x37.4375
      Block <h1> at (0,0) size 784x0
        Text "a"
      Block <p> at (0,21.4375) size 784x0
        Text "b"
      Block <p> at (0,37.4375) size 784x0
        Text "c"
)"));
}
