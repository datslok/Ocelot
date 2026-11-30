#pragma once

#include "dom/known_names.h"
#include "dom/namespace.h"

#include <optional>
#include <string_view>

namespace html {

// The tree construction's name tables for foreign content, the spec's text: the tokenizer lowers every name, and
// these give SVG's and MathML's back their case and the namespaced attributes their namespace. Each is a sorted table
// found by binary search on the lowered text; the names it gives are known local names (src/dom/known_names.txt), so
// nothing is interned. Only foreign elements look anything up.

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inforeign, the "any other start tag" table: the
// SVG element name for a lowered tag name, if the table has it.
std::optional<dom::LocalName> adjustedSvgTagName(std::u16string_view loweredName);

// https://html.spec.whatwg.org/multipage/parsing.html#adjust-svg-attributes, for one attribute's name.
std::optional<dom::LocalName> adjustedSvgAttributeName(std::u16string_view loweredName);

// https://html.spec.whatwg.org/multipage/parsing.html#adjust-mathml-attributes, for one attribute's name.
std::optional<dom::LocalName> adjustedMathmlAttributeName(std::u16string_view loweredName);

// https://html.spec.whatwg.org/multipage/parsing.html#adjust-foreign-attributes: a namespaced attribute's prefix,
// local name and namespace for its qualified name, as `xlink:href`.
struct ForeignAttributeName {
    std::optional<dom::LocalName> prefix;
    dom::LocalName localName;
    dom::Namespace namespaceUri;
};
std::optional<ForeignAttributeName> adjustedForeignAttributeName(std::u16string_view qualifiedName);

} // namespace html
