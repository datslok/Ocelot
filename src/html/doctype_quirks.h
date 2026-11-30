#pragma once

#include "dom/document.h"
#include "html/token.h"

namespace html {

// The document's mode a DOCTYPE token sets in the "initial" insertion mode
// (https://html.spec.whatwg.org/multipage/parsing.html#the-initial-insertion-mode): its 63 quirks conditions, then
// its 4 limited-quirks ones, identifiers compared ASCII case-insensitively. Cost: at most 59 comparisons of a short
// identifier, once per document.
dom::DocumentMode documentModeFor(const Doctype& doctype);

} // namespace html
