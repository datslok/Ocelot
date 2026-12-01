#pragma once

#include "layout/box_tree.h"
#include "layout/fragment.h"

#include <string>

namespace layout {

// The box tree as --dump layout writes it, in UTF-8: a line per box, two spaces per level of depth, then Viewport,
// Block <name>, Block (anonymous), Inline <name>, LineBreak <name> or Text "text" with \n, \t, \" and \\ escaped and
// other control characters as \xHH. Names as dom::printedName. Walked without recursion.
std::string printBoxTree(const BoxTree& tree);

// The same with each box that has a fragment in the layout below viewport given its place and size, as WebKit's
// render tree dumps: " at (x,y) size WxH", relative to its parent's fragment, in exact px (layout::toString).
std::string printBoxTree(const BoxTree& tree, const Fragment* viewport);

} // namespace layout
