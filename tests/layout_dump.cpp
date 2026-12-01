#include "layout_dump.h"

#include "laid_out_page.h"

#include "layout/box_tree_printer.h"

namespace test {

std::string layoutOf(std::u16string_view markup, int width, int height) {
    const LaidOutPage page(markup, width, height);
    return layout::printBoxTree(page.tree, &page.viewport);
}

} // namespace test
