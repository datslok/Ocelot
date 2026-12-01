#include "test.h"

#include "layout_dump.h"

#include <string>

// Lines (CSS 2.1 §9.4.2, §10.8; CSS Text 3 §4.1.2; docs/research/FIRST_LAYOUT.md): text runs shaped, lines filled
// greedily from the break opportunities, their heights from the fonts. Every face Ahem: at 16 px each character is
// 16 px wide and a line 13 + 3 = 16 px. A viewport 116 px wide leaves body 100.

using test::layoutOf;

// Each line as full as fits: "aaa bbb" is 112 px, so each word gets a line; the space ending a line hangs, out of its
// width and its run.
TEST(inlineLayoutFillsLinesGreedily) {
    CHECK_EQUAL(layoutOf(u"<p>aaa bbb ccc</p>", 116), std::string(R"(Viewport at (0,0) size 116x600
  Block <html> at (0,0) size 116x80
    Block <body> at (8,16) size 100x48
      Block <p> at (0,0) size 100x48
        Text "aaa bbb ccc"
          text run at (0,0) width 48: "aaa"
          text run at (0,16) width 48: "bbb"
          text run at (0,32) width 48: "ccc"
)"));
}

// §4.1.2: the hanging space does not count against the width: "aaaaaa" is 96 px and fits, its space after it.
TEST(inlineLayoutHangsTheSpaceAtALinesEnd) {
    CHECK_EQUAL(layoutOf(u"<p>aaaaaa b</p>", 116), std::string(R"(Viewport at (0,0) size 116x600
  Block <html> at (0,0) size 116x64
    Block <body> at (8,16) size 100x32
      Block <p> at (0,0) size 100x32
        Text "aaaaaa b"
          text run at (0,0) width 96: "aaaaaa"
          text run at (0,16) width 16: "b"
)"));
}

// A word wider than the line overflows on a line of its own (overflow-wrap: normal).
TEST(inlineLayoutOverflowsAWordTooLong) {
    CHECK_EQUAL(layoutOf(u"<p>aaaaaaaaa b</p>", 116), std::string(R"(Viewport at (0,0) size 116x600
  Block <html> at (0,0) size 116x64
    Block <body> at (8,16) size 100x32
      Block <p> at (0,0) size 100x32
        Text "aaaaaaaaa b"
          text run at (0,0) width 144: "aaaaaaaaa"
          text run at (0,16) width 16: "b"
)"));
}

// §4.1.2: a collapsible space at a line's start is removed.
TEST(inlineLayoutRemovesTheSpaceAtALinesStart) {
    CHECK_EQUAL(layoutOf(u"<p> a</p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x48
    Block <body> at (8,16) size 784x16
      Block <p> at (0,0) size 784x16
        Text " a"
          text run at (0,0) width 16: "a"
)"));
}

// br ends its line; a line of a br alone still has a height (it ends in a forced break, §9.4.2).
TEST(inlineLayoutBreaksAtBr) {
    CHECK_EQUAL(layoutOf(u"<p>a<br>b</p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x64
    Block <body> at (8,16) size 784x32
      Block <p> at (0,0) size 784x32
        Text "a"
          text run at (0,0) width 16: "a"
        LineBreak <br>
        Text "b"
          text run at (0,16) width 16: "b"
)"));
    CHECK_EQUAL(layoutOf(u"<p><br></p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x48
    Block <body> at (8,16) size 784x16
      Block <p> at (0,0) size 784x16
        LineBreak <br>
)"));
}

// §10.8.1 with line-height normal: big's 19.2 px Ahem has 15 px above its baseline and 4 below, the line's highest and
// lowest, so the line is 19 px; its run is 19.2 px wide, 19.1875 in 1/64 px.
TEST(inlineLayoutMakesLinesAsTallAsTheirFonts) {
    CHECK_EQUAL(layoutOf(u"<p>a<big>b</big></p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x51
    Block <body> at (8,16) size 784x19
      Block <p> at (0,0) size 784x19
        Text "a"
          text run at (0,0) width 16: "a"
        Inline <big>
          Text "b"
            text run at (16,0) width 19.1875: "b"
)"));
}

// §9.4.2: a line of collapsed white space alone is as if it did not exist, so its block collapses through.
TEST(inlineLayoutDropsLinesOfWhiteSpaceAlone) {
    CHECK_EQUAL(layoutOf(u"<p>a</p><div> </div><p>b</p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x80
    Block <body> at (8,16) size 784x48
      Block <p> at (0,0) size 784x16
        Text "a"
          text run at (0,0) width 16: "a"
      Block <div> at (0,32) size 784x0
        Text " "
      Block <p> at (0,32) size 784x16
        Text "b"
          text run at (0,0) width 16: "b"
)"));
}

// pre keeps its spaces and breaks at its line feed, which takes no width; 13 px Ahem has lines of 10 + 3.
TEST(inlineLayoutKeepsPreAsWritten) {
    CHECK_EQUAL(layoutOf(u"<pre>a  b\nc</pre>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x52
    Block <body> at (8,13) size 784x26
      Block <pre> at (0,0) size 784x26
        Text "a  b\nc"
          text run at (0,0) width 52: "a  b"
          text run at (0,13) width 13: "c"
)"));
}

// A block inside an inline ends the line before it and starts a new one after, laid out between them at the full width.
TEST(inlineLayoutPlacesABlockInsideAnInlineBetweenLines) {
    CHECK_EQUAL(layoutOf(u"<div><span>a<div>b</div>c</span></div>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x64
    Block <body> at (8,8) size 784x48
      Block <div> at (0,0) size 784x48
        Inline <span>
          Text "a"
            text run at (0,0) width 16: "a"
          Block <div> at (0,16) size 784x16
            Text "b"
              text run at (0,0) width 16: "b"
          Text "c"
            text run at (0,32) width 16: "c"
)"));
}

// nowrap's text stays on one line, past the block's width.
TEST(inlineLayoutKeepsNowrapOnOneLine) {
    CHECK_EQUAL(layoutOf(u"<p><nobr>aaa bbb ccc</nobr></p>", 116), std::string(R"(Viewport at (0,0) size 116x600
  Block <html> at (0,0) size 116x48
    Block <body> at (8,16) size 100x16
      Block <p> at (0,0) size 100x16
        Inline <nobr>
          Text "aaa bbb ccc"
            text run at (0,0) width 176: "aaa bbb ccc"
)"));
}

// A text node over several lines has a run on each; a line's runs follow its items.
TEST(inlineLayoutSplitsTextIntoARunALine) {
    CHECK_EQUAL(layoutOf(u"<p>aaa <b>bbb ccc</b></p>", 116), std::string(R"(Viewport at (0,0) size 116x600
  Block <html> at (0,0) size 116x80
    Block <body> at (8,16) size 100x48
      Block <p> at (0,0) size 100x48
        Text "aaa "
          text run at (0,0) width 48: "aaa"
        Inline <b>
          Text "bbb ccc"
            text run at (0,16) width 48: "bbb"
            text run at (0,32) width 48: "ccc"
)"));
}

// pre's spaces are not collapsible: kept at a line's start and its end, in the run and its width.
TEST(inlineLayoutKeepsPresSpacesAtTheEdges) {
    CHECK_EQUAL(layoutOf(u"<pre>  a  \nb</pre>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x52
    Block <body> at (8,13) size 784x26
      Block <pre> at (0,0) size 784x26
        Text "  a  \nb"
          text run at (0,0) width 65: "  a  "
          text run at (0,13) width 13: "b"
)"));
}

// A line that fits exactly is taken: "aa aaa" is 96 px in body's 96.
TEST(inlineLayoutTakesALineThatFitsExactly) {
    CHECK_EQUAL(layoutOf(u"<p>aa aaa b</p>", 112), std::string(R"(Viewport at (0,0) size 112x600
  Block <html> at (0,0) size 112x64
    Block <body> at (8,16) size 96x32
      Block <p> at (0,0) size 96x32
        Text "aa aaa b"
          text run at (0,0) width 96: "aa aaa"
          text run at (0,16) width 16: "b"
)"));
}

// A block inside an inline keeps its own margins between the lines: blockquote's 16 above and below, 40 each side.
TEST(inlineLayoutKeepsTheMarginsOfABlockInsideAnInline) {
    CHECK_EQUAL(layoutOf(u"<div><span>a<blockquote>b</blockquote>c</span></div>"),
                std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x96
    Block <body> at (8,8) size 784x80
      Block <div> at (0,0) size 784x80
        Inline <span>
          Text "a"
            text run at (0,0) width 16: "a"
          Block <blockquote> at (40,32) size 704x16
            Text "b"
              text run at (0,0) width 16: "b"
          Text "c"
            text run at (0,64) width 16: "c"
)"));
}

// A block inside an inline collapses its margins as a sibling block would, the lines of nothing around it being phantom
// (docs/research/BLOCK_IN_INLINE.md): p's 16 through the anonymous block with body's 8, so body is at 16; p's bottom 16
// with the next p's top, one 16 gap.
TEST(inlineLayoutCollapsesABlockInsideAnInlineWithTheBlocksAroundIt) {
    CHECK_EQUAL(layoutOf(u"<span><p>a</p></span><p>b</p>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x80
    Block <body> at (8,16) size 784x48
      Block (anonymous) at (0,0) size 784x16
        Inline <span>
          Block <p> at (0,0) size 784x16
            Text "a"
              text run at (0,0) width 16: "a"
      Block <p> at (0,32) size 784x16
        Text "b"
          text run at (0,0) width 16: "b"
)"));
}

// A line before it stops its top margin (16 below "a"); its bottom margin adjoins the div's bottom and collapses on out
// with body's 8, so the div ends at the p and body's margin below is 16.
TEST(inlineLayoutCollapsesABlockInsideAnInlineWithItsParentsBottom) {
    CHECK_EQUAL(layoutOf(u"<div><span>a<p>b</p></span></div>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x72
    Block <body> at (8,8) size 784x48
      Block <div> at (0,0) size 784x48
        Inline <span>
          Text "a"
            text run at (0,0) width 16: "a"
          Block <p> at (0,32) size 784x16
            Text "b"
              text run at (0,0) width 16: "b"
)"));
}

// Two blocks in one inline: their 16s collapse into one gap, as siblings'.
TEST(inlineLayoutCollapsesTwoBlocksInsideAnInline) {
    CHECK_EQUAL(layoutOf(u"<div><span><p>a</p><p>b</p></span></div>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x80
    Block <body> at (8,16) size 784x48
      Block <div> at (0,0) size 784x48
        Inline <span>
          Block <p> at (0,0) size 784x16
            Text "a"
              text run at (0,0) width 16: "a"
          Block <p> at (0,32) size 784x16
            Text "b"
              text run at (0,0) width 16: "b"
)"));
}

// An empty block inside an inline collapses through, and so does the anonymous block holding it: its 16 counts once
// between the divs, the anonymous block after the margins above it, as an empty sibling's.
TEST(inlineLayoutCollapsesThroughAnEmptyBlockInsideAnInline) {
    CHECK_EQUAL(layoutOf(u"<div>x</div><span><p></p></span><div>y</div>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x64
    Block <body> at (8,8) size 784x48
      Block <div> at (0,0) size 784x16
        Text "x"
          text run at (0,0) width 16: "x"
      Block (anonymous) at (0,32) size 784x0
        Inline <span>
          Block <p> at (0,0) size 784x0
      Block <div> at (0,32) size 784x16
        Text "y"
          text run at (0,0) width 16: "y"
)"));
}

// Inside nested inlines the same: p's top collapses out to body's, and its bottom 16 lies between it and the line "c".
TEST(inlineLayoutCollapsesABlockInsideNestedInlines) {
    CHECK_EQUAL(layoutOf(u"<div><span><b><p>a</p></b></span>c</div>"), std::string(R"(Viewport at (0,0) size 800x600
  Block <html> at (0,0) size 800x72
    Block <body> at (8,16) size 784x48
      Block <div> at (0,0) size 784x48
        Inline <span>
          Inline <b>
            Block <p> at (0,0) size 784x16
              Text "a"
                text run at (0,0) width 16: "a"
        Text "c"
          text run at (0,32) width 16: "c"
)"));
}

// A character's width is all its glyphs': Ahem has no combining acute, so its missing-glyph box joins the e's cluster
// with its advance zeroed as a mark's (by Unicode's category, the font having no GDEF): 16 + 0, then x.
TEST(inlineLayoutWidensACharacterByEachOfItsGlyphs) {
    const std::u16string markup = std::u16string(u"<p>e") + char16_t{0x301} + u"x</p>";
    const std::string dump = layoutOf(markup);
    CHECK(dump.find("text run at (0,0) width 32: ") != std::string::npos);
}
