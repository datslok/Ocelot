#pragma once

#include "dom/element.h"
#include "html/tokenizer.h"

namespace html {

inline bool isHtml(const dom::Element& element, dom::LocalName localName) {
    return element.is(dom::Namespace::html, localName);
}

// https://html.spec.whatwg.org/multipage/parsing.html#special
bool isSpecial(const dom::Element& element);

// Popped by https://html.spec.whatwg.org/multipage/parsing.html#generate-implied-end-tags: dd, dt, li, optgroup,
// option, p, rb, rp, rt, rtc.
bool hasImpliedEndTag(const dom::Element& element);

// Popped by https://html.spec.whatwg.org/multipage/parsing.html#generate-all-implied-end-tags-thoroughly: those and
// caption, colgroup, tbody, td, tfoot, th, thead, tr.
bool hasImpliedEndTagThoroughly(const dom::Element& element);

// https://html.spec.whatwg.org/multipage/parsing.html#foster-parent: an HTML table, tbody, tfoot, thead or tr, which
// with foster parenting enabled sends what would be inserted into it before the table.
bool causesFosterParenting(const dom::Element& element);

// h1 to h6.
bool isHeadingName(dom::LocalName localName);

// https://html.spec.whatwg.org/multipage/parsing.html#mathml-text-integration-point: MathML mi, mo, mn, ms, mtext.
bool isMathmlTextIntegrationPoint(const dom::Element& element);

// https://html.spec.whatwg.org/multipage/parsing.html#html-integration-point: SVG foreignObject, desc and title, and
// MathML annotation-xml with an encoding of text/html or application/xhtml+xml. The spec reads the encoding from the
// element's start tag, whose attributes the parser's element holds unchanged.
bool isHtmlIntegrationPoint(const dom::Element& element);

// The foreign content rules' breakout start tags
// (https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inforeign): the 44 names, and font when it has
// a color, face or size attribute, given by its token's attribute names.
bool isForeignBreakoutStartTag(dom::LocalName localName, bool fontHasColorFaceOrSize);

// The tokenizer state for an HTML element's contents: RCDATA for title and textarea; RAWTEXT for style, xmp, iframe,
// noembed, noframes, and noscript with scripting; script data; PLAINTEXT; data for any other. Fragment parsing's switch
// on its context (step 11), and the head scan's at a start tag, where the tree builder makes the same switch.
State contentStateFor(dom::LocalName localName, bool scripting);

} // namespace html
