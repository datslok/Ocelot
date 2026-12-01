#pragma once

#include "css/declaration.h"
#include "dom/element.h"

#include <cstdint>
#include <span>

namespace css {

// The declarations HTML's default rules give an element by its tag name alone, in the rules' order
// (https://html.spec.whatwg.org/multipage/rendering.html#non-replaced-elements): empty for an element of another
// namespace or a tag no rule names. Until the CSS parser reads the spec's sheet as text, which replaces this table
// (docs/research/FIRST_LAYOUT.md, option C).
std::span<const Declaration> defaultDeclarations(const dom::Element& element);

// A view-source document's own sheet, applied after HTML's as Chromium's view-source.css (docs/research/TAB_STOPS.md):
// the source's pre takes tab-size 4, as Chromium and Firefox show source. Empty in any other document.
std::span<const Declaration> viewSourceDeclarations(const dom::Element& element);

} // namespace css
