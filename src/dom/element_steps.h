#pragma once

#include "dom/element.h"

#include <string>

namespace dom {

// The steps other specs give nodes (https://dom.spec.whatwg.org/#concept-node-insert-ext and the rest), by the
// element's namespace and local name: a switch here, called from insert, remove, appending an attribute and the
// parser. Only HTML's option and selectedcontent define any yet; scripts, styles, images and frames add theirs here.

// https://dom.spec.whatwg.org/#concept-node-insert-ext
void runInsertionSteps(Node& inserted);

// https://dom.spec.whatwg.org/#concept-node-post-connection-ext, and whether a node has any: insert gathers only
// those, the rest doing nothing.
bool hasPostConnectionSteps(const Node& node);
void runPostConnectionSteps(Node& connected);

// https://dom.spec.whatwg.org/#concept-node-remove-ext. None of the steps built yet read isSubtreeRoot or oldParent,
// the spec's arguments, so they are not passed.
void runRemovingSteps(Node& removed);

// https://dom.spec.whatwg.org/#concept-element-attributes-change-ext: oldValue and value null for an attribute that
// was or is absent. No step built yet reads the attribute's namespace, so it is not passed.
void runAttributeChangeSteps(Element& element, LocalName localName, const std::u16string* oldValue,
                             const std::u16string* value);

// https://html.spec.whatwg.org/multipage/infrastructure.html#html-element-children-parsed-steps, run by the parser when
// it finishes parsing an element's children.
void runChildrenParsedSteps(Element& element);

} // namespace dom
