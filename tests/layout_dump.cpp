#include "layout_dump.h"

#include "ahem_font_files.h"

#include "css/style_resolver.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "layout/block_layout.h"
#include "layout/box_tree.h"
#include "layout/box_tree_printer.h"
#include "layout/font_cache.h"

namespace test {

std::string layoutOf(std::u16string_view markup, int width, int height) {
    dom::Document document;
    html::parseDocument(markup, document, false);
    css::StyleSettings settings;
    css::StyleResolver resolver(settings);
    const layout::BoxTree tree(document, resolver);
    AhemFontFiles files;
    layout::FontCache fonts(files);
    const layout::Fragment viewport = layout::layoutDocument(tree, layout::LayoutUnit::fromInt(width),
                                                             layout::LayoutUnit::fromInt(height), fonts);
    return layout::printBoxTree(tree, &viewport);
}

} // namespace test
