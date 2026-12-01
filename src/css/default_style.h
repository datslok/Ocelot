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

} // namespace css
