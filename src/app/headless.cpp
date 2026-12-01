#include "app/headless.h"

#include "app/system_font_files.h"
#include "app/write_file.h"
#include "base/ascii.h"
#include "css/style_resolver.h"
#include "dom/document.h"
#include "dom/tree_printer.h"
#include "html/tree_builder.h"
#include "layout/block_layout.h"
#include "layout/box_tree.h"
#include "layout/box_tree_printer.h"
#include "platform/mapped_file.h"

#include <array>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string_view>

namespace app {

namespace {

// Chromium's extensions for application/xhtml+xml (net/base/mime_util.cc), and XML's own.
bool isXml(const std::filesystem::path& page) {
    const std::string extension = page.extension().string();
    constexpr std::array<std::string_view, 4> xmlExtensions = {".xhtml", ".xht", ".xhtm", ".xml"};
    for (const std::string_view xml : xmlExtensions) {
        if (base::equalsIgnoringAsciiCase(extension, xml)) {
            return true;
        }
    }
    return false;
}

// Why a file could not be read, for a person.
std::string_view describe(platform::FileError error) {
    if (error == platform::FileError::NotFound) {
        return "not found";
    }
    return "unreadable";
}

// What the run asked for, of the parsed document: its tree, or its boxes laid out in the headless viewport.
std::string dumpOf(const dom::Document& document, DumpKind kind, const BrowserSettings& settings,
                   layout::FontFileSource& fontFiles) {
    if (kind == DumpKind::dom) {
        return dom::printTree(document);
    }
    css::StyleResolver resolver(settings.style);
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
    const std::filesystem::path page(run.page);
    if (isXml(page)) {
        return run.page + " is XML, and Ocelot has no XML parser yet";
    }
    const std::expected<platform::MappedFile, platform::FileError> file = platform::MappedFile::open(page);
    // An empty file maps nothing, but is a page all the same: no bytes.
    std::span<const std::uint8_t> bytes;
    if (file) {
        bytes = file->bytes();
    } else if (file.error() != platform::FileError::Empty) {
        return "Could not read " + run.page + ": " + std::string(describe(file.error()));
    }
    dom::Document document;
    // Scripting is off: there is no JS, and a document without a browsing context has scripting disabled
    // (https://html.spec.whatwg.org/multipage/webappapis.html#concept-n-noscript), so noscript holds markup. Chrome's
    // --dump-dom runs scripts and parses it as text.
    html::parseDocumentBytes(bytes, document,
                             {.transportEncoding = std::nullopt,
                              .fallback = settings.html.fallbackEncoding,
                              .scripting = false,
                              .wholeLocalFile = true});
    if (!writeFile(run.out, dumpOf(document, run.dump, settings, fonts))) {
        return "Could not write " + run.out;
    }
    return std::nullopt;
}

} // namespace app
