#pragma once

#include "dom/element.h"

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

// h1 to h6.
bool isHeadingName(dom::LocalName localName);

} // namespace html
