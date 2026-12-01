#include "laid_out_page.h"

#include "html/tree_builder.h"
#include "html/view_source.h"
#include "layout/block_layout.h"

#include <utility>

namespace test {

namespace {

// The document parsed first, so the box tree after it sees its nodes.
const dom::Document& parsed(dom::Document& document, std::u16string_view markup) {
    html::parseDocument(markup, document, false);
    return document;
}

const dom::Document& built(dom::Document& document, Source source) {
    html::buildSourceDocument(std::move(source.text), document);
    return document;
}

} // namespace

LaidOutPage::LaidOutPage(std::u16string_view markup, int width, int height)
    : resolver(settings), fonts(files), tree(parsed(document, markup), resolver),
      viewport(layout::layoutDocument(tree, layout::LayoutUnit::fromInt(width), layout::LayoutUnit::fromInt(height),
                                      fonts)) {}

LaidOutPage::LaidOutPage(Source source, int width, int height)
    : resolver(settings), fonts(files), tree(built(document, std::move(source)), resolver),
      viewport(layout::layoutDocument(tree, layout::LayoutUnit::fromInt(width), layout::LayoutUnit::fromInt(height),
                                      fonts)) {}

} // namespace test
