#pragma once

#include "dom/node.h"

#include <string>

namespace dom {

// The tree below parent as html5lib's tree construction tests write it (WPT's html/syntax/parsing/*.dat, the format
// in html5lib-tests' tree-construction README), in UTF-8: a line per node, "| " and two spaces per level of depth,
// then <name> for an element (<svg name> and <math name> in those namespaces) with its attributes sorted on the lines
// below it, "text", <!-- comment -->, <!DOCTYPE name "public" "system">, <?target data?>, and a template's contents
// as "content" a level below the template. The tree is walked without recursion, so no depth overflows the stack.
std::string printTree(const Node& parent);

class Element;

// The element's name as the tree prints it, in UTF-8: its local name, after "svg " or "math " in those namespaces.
std::string printedName(const Element& element);

} // namespace dom
