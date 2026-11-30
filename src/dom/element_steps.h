#pragma once

#include "dom/element.h"

#include <string>

namespace dom {

// The steps other specs give nodes (https://dom.spec.whatwg.org/#concept-node-insert-ext and the rest), by the
// element's namespace and local name: a switch here, called from insert, remove and appending an attribute. Only
// HTML's option and select define any yet; scripts, styles, images and frames add theirs here.

// https://dom.spec.whatwg.org/#concept-node-insert-ext
void runInsertionSteps(Node& inserted);

// https://dom.spec.whatwg.org/#concept-node-remove-ext. None of the steps built yet read isSubtreeRoot or oldParent,
// the spec's arguments, so they are not passed.
void runRemovingSteps(Node& removed);

// https://dom.spec.whatwg.org/#concept-element-attributes-change-ext: oldValue and value null for an attribute that
// was or is absent. No step built yet reads the attribute's namespace, so it is not passed.
void runAttributeChangeSteps(Element& element, LocalName localName, const std::u16string* oldValue,
                             const std::u16string* value);

} // namespace dom
