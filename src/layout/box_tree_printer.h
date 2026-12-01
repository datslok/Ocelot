#pragma once

#include "layout/box_tree.h"

#include <string>

namespace layout {

// The box tree as --dump layout writes it, in UTF-8: a line per box, two spaces per level of depth, then Viewport,
// Block <name>, Block (anonymous), Inline <name>, LineBreak <name> or Text "text" with \n, \t, \" and \\ escaped and
// other control characters as \xHH. Names as dom::printedName. Walked without recursion.
std::string printBoxTree(const BoxTree& tree);

} // namespace layout
