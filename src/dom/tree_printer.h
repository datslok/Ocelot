#pragma once

#include "dom/node.h"

#include <string>

namespace dom {

// The tree below parent as html5lib's tree construction tests write it (WPT's html/syntax/parsing/*.dat, the format
// in html5lib-tests' tree-construction README), in UTF-8: a line per node, "| " and two spaces per level of depth,
// then <name> for an element (<svg name> and <math name> in those namespaces) with its attributes sorted on the lines
// below it, "text", <!-- comment -->, <!DOCTYPE name "public" "system">, <?target data?>. The tree is walked by its
// links, not by recursion, so no depth overflows the stack.
std::string printTree(const Node& parent);

} // namespace dom
