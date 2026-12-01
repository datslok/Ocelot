#include "test.h"

#include "css/style_resolver.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "layout/box_tree.h"
#include "layout/inline_content.h"

#include <string>
#include <string_view>

// An inline formatting context's content gathered as one string with items (Chromium's CollectInlines;
// docs/research/FIRST_LAYOUT.md), white space collapsed by CSS Text 3 §4.1.1 across elements, and its break
// opportunities.

namespace {

// The first block of inline content in tree order.
const layout::Box* firstInlineBlock(const layout::Box& box) {
    if (box.kind == layout::BoxKind::block && box.childrenInline && box.firstChild != nullptr) {
        return &box;
    }
    for (const layout::Box* child = box.firstChild; child != nullptr; child = child->nextSibling) {
        if (const layout::Box* found = firstInlineBlock(*child)) {
            return found;
        }
    }
    return nullptr;
}

std::string ascii(std::u16string_view text) {
    std::string out;
    for (const char16_t character : text) {
        if (character == u'\n') {
            out += "\\n";
        } else if (character == u'\t') {
            out += "\\t";
        } else if (character == char16_t{0xFFFC}) {
            out += "[obj]";
        } else {
            out += static_cast<char>(character);
        }
    }
    return out;
}

// "text|items|breaks": the string, each item as kind and range, each break's position, ! for a mandatory one.
std::string gathered(std::u16string_view markup) {
    dom::Document document;
    html::parseDocument(markup, document, false);
    css::StyleSettings settings;
    css::StyleResolver resolver(settings);
    const layout::BoxTree tree(document, resolver);
    const layout::Box* block = firstInlineBlock(tree.viewport());
    if (block == nullptr) {
        return "no inline content";
    }
    const layout::InlineContent content = layout::collectInlineContent(*block);
    std::string out = ascii(content.text) + "|";
    for (const layout::InlineItem& item : content.items) {
        switch (item.kind) {
        case layout::InlineItemKind::text:
            out += "text";
            break;
        case layout::InlineItemKind::openBox:
            out += "open";
            break;
        case layout::InlineItemKind::closeBox:
            out += "close";
            break;
        case layout::InlineItemKind::forcedBreak:
            out += "break";
            break;
        case layout::InlineItemKind::block:
            out += "block";
            break;
        }
        out += std::to_string(item.start) + "-" + std::to_string(item.end) + " ";
    }
    out += "|";
    for (const unicode::BreakOpportunity& opportunity : content.breaks) {
        out += std::to_string(opportunity.position) + (opportunity.mandatory ? "! " : " ");
    }
    return out;
}

} // namespace

// Text and inline boxes as items over one string; open and close take no characters.
TEST(inlineContentGathersTextAndBoxes) {
    CHECK_EQUAL(gathered(u"<p>Hello <b>bold</b> world</p>"),
                std::string("Hello bold world|text0-6 open6-6 text6-10 close10-10 text10-16 |6 11 16! "));
}

// §4.1.1 rule 4: a collapsible space after another collapses, even across an inline's boundary.
TEST(inlineContentCollapsesSpacesAcrossElements) {
    CHECK_EQUAL(gathered(u"<p>a <b> b</b></p>"), std::string("a b|text0-2 open2-2 text2-3 close3-3 |2 3! "));
    CHECK_EQUAL(gathered(u"<p><b>a </b> b</p>"), std::string("a b|open0-0 text0-2 close2-2 text2-3 |2 3! "));
}

// §4.1.1 rules 1 to 3: spaces and tabs around a segment break go, the break becomes a space (for Latin text), tabs
// become spaces; runs of them one space.
TEST(inlineContentTurnsSegmentBreaksAndTabsIntoOneSpace) {
    CHECK_EQUAL(gathered(u"<p>a \n\t b\n\nc\td</p>"), std::string("a b c d|text0-7 |2 4 6 7! "));
}

// Spaces at a line's start and end are phase II's, done when lines are filled: kept here.
TEST(inlineContentKeepsSpacesAtTheEdges) {
    CHECK_EQUAL(gathered(u"<p>\n  a  \n</p>"), std::string(" a |text0-3 |1 3! "));
}

// white-space-collapse: preserve keeps spaces, tabs and segment breaks, each break a mandatory one.
TEST(inlineContentPreservesPre) {
    CHECK_EQUAL(gathered(u"<pre>a  b\n\tc</pre>"), std::string("a  b\\n\\tc|text0-7 |5! 7! "));
}

// br is a forced break, a line feed in the string as Chromium's. The space after it follows no space, so it stays:
// phase II removes it at the line's start.
TEST(inlineContentBreaksAtBr) {
    CHECK_EQUAL(gathered(u"<p>a <br> b</p>"), std::string("a \\n b|text0-2 break2-3 text3-5 |3! 4 5! "));
}

// A block inside an inline is one object replacement character, as Chromium's atomic inlines.
TEST(inlineContentHoldsABlockInsideAnInline) {
    CHECK_EQUAL(gathered(u"<div><span>a<div>b</div>c</span></div>"),
                std::string("a[obj]c|open0-0 text0-1 block1-2 text2-3 close3-3 |1 2 3! "));
    // Not a space: the space after it stays.
    CHECK_EQUAL(gathered(u"<div><span>a <div>b</div> c</span></div>"),
                std::string("a [obj] c|open0-0 text0-2 block2-3 text3-5 close5-5 |2 4 5! "));
}

// text-wrap-mode: nowrap takes the breaks inside it away (CSS Text 3 §5: the character before the break decides);
// the one after its last space too.
TEST(inlineContentKeepsNowrapUnbroken) {
    CHECK_EQUAL(gathered(u"<p>a b <nobr>c d </nobr>e</p>"),
                std::string("a b c d e|text0-4 open4-4 text4-8 close8-8 text8-9 |2 4 9! "));
}

// A text node of collapsed space alone keeps its item, empty: a box still maps to its place.
TEST(inlineContentKeepsEmptiedTextItems) {
    CHECK_EQUAL(gathered(u"<p>a <i> </i>b</p>"), std::string("a b|text0-2 open2-2 text2-2 close2-2 text2-3 |2 3! "));
    // An inline box with nothing in it opens and closes.
    CHECK_EQUAL(gathered(u"<p>a<b></b>b</p>"), std::string("ab|text0-1 open1-1 close1-1 text1-2 |2! "));
}
