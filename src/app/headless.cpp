#include "app/headless.h"

#include "app/page_file.h"
#include "app/system_font_files.h"
#include "app/write_file.h"
#include "css/color_scheme.h"
#include "css/style_resolver.h"
#include "dom/document.h"
#include "dom/tree_printer.h"
#include "layout/block_layout.h"
#include "layout/box_tree.h"
#include "layout/box_tree_printer.h"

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

std::optional<std::string> dumpPage(const HeadlessRun& run, const BrowserSettings& settings,
                                    layout::FontFileSource& fonts) {
    dom::Document document;
    if (std::optional<std::string> error = readPage(run.page, settings.html, document)) {
        return error;
    }
    if (!writeFile(run.out, dumpOf(document, run.dump, settings, fonts))) {
        return "Could not write " + run.out;
    }
    return std::nullopt;
}

} // namespace app
