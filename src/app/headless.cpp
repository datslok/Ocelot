#include "app/headless.h"

#include "app/page_file.h"
#include "app/page_view.h"
#include "app/system_font_files.h"
#include "app/write_file.h"
#include "css/color_scheme.h"
#include "css/style_resolver.h"
#include "dom/document.h"
#include "dom/tree_printer.h"
#include "image/png_writer.h"
#include "layout/block_layout.h"
#include "layout/box_tree.h"
#include "layout/box_tree_printer.h"

#include <utility>

namespace app {

namespace {

// What the run asked for, of the parsed document: its tree, or its boxes laid out in the headless viewport.
std::string dumpOf(const dom::Document& document, DumpKind kind, const BrowserSettings& settings,
                   layout::FontFileSource& fontFiles) {
    if (kind == DumpKind::dom) {
        return dom::printTree(document);
    }
    const css::ColorScheme scheme =
        css::usedColorScheme(css::pageSupportedColorSchemes(document), settings.appearance.colorScheme);
    css::StyleResolver resolver(settings.style, scheme);
    const layout::BoxTree tree(document, resolver);
    layout::FontCache fonts(fontFiles);
    const layout::Fragment viewport =
        layout::layoutDocument(tree, layout::LayoutUnit::fromInt(static_cast<int>(settings.headless.width)),
                               layout::LayoutUnit::fromInt(static_cast<int>(settings.headless.height)), fonts);
    return layout::printBoxTree(tree, &viewport);
}

} // namespace

std::optional<std::string> dumpPage(const HeadlessRun& run, const BrowserSettings& settings) {
    SystemFontFiles systemFonts;
    return dumpPage(run, settings, systemFonts);
}

base::PixelBuffer paintPage(std::unique_ptr<dom::Document> document, const BrowserSettings& settings,
                            layout::FontFileSource& fonts) {
    PageView page(std::move(document), settings.style, settings.appearance.colorScheme, fonts, settings.text);
    base::PixelBuffer picture(static_cast<int>(settings.headless.width), static_cast<int>(settings.headless.height));
    page.paint(picture, picture.bounds());
    return picture;
}

std::optional<std::string> dumpPage(const HeadlessRun& run, const BrowserSettings& settings,
                                    layout::FontFileSource& fonts) {
    auto document = std::make_unique<dom::Document>();
    if (std::optional<std::string> error = readPage(run.page, settings.html, *document)) {
        return error;
    }
    const bool written = run.dump == DumpKind::png
                             ? writeFile(run.out, image::encodePng(paintPage(std::move(document), settings, fonts)))
                             : writeFile(run.out, dumpOf(*document, run.dump, settings, fonts));
    if (!written) {
        return "Could not write " + run.out;
    }
    return std::nullopt;
}

} // namespace app
