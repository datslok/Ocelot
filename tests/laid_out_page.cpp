#include "laid_out_page.h"

#include "html/tree_builder.h"
#include "layout/block_layout.h"

namespace test {

namespace {

// The document parsed first, so the box tree after it sees its nodes.
const dom::Document& parsed(dom::Document& document, std::u16string_view markup) {
    html::parseDocument(markup, document, false);
    return document;
}

} // namespace

LaidOutPage::LaidOutPage(std::u16string_view markup, int width, int height)
    : resolver(settings), fonts(files), tree(parsed(document, markup), resolver),
      viewport(layout::layoutDocument(tree, layout::LayoutUnit::fromInt(width), layout::LayoutUnit::fromInt(height),
                                      fonts)) {}

} // namespace test
