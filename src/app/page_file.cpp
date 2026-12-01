#include "app/page_file.h"

#include "base/ascii.h"
#include "html/tree_builder.h"
#include "html/view_source.h"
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

constexpr std::string_view viewSourceScheme = "view-source:";

// A URL's scheme is ASCII case-insensitive (https://url.spec.whatwg.org/#scheme-state, step 1 lowercases it).
bool isViewSource(std::string_view address) {
    return address.size() >= viewSourceScheme.size() &&
           base::equalsIgnoringAsciiCase(address.substr(0, viewSourceScheme.size()), viewSourceScheme);
}

} // namespace

std::string toggledViewSource(std::string_view address) {
    if (isViewSource(address)) {
        return std::string(address.substr(viewSourceScheme.size()));
    }
    return std::string(viewSourceScheme) + std::string(address);
}

std::optional<std::string> readPage(const std::string& address, const html::HtmlSettings& settings,
                                    dom::Document& document) {
    const bool viewSource = isViewSource(address);
    const std::string path = viewSource ? address.substr(viewSourceScheme.size()) : address;
    const std::filesystem::path page(path);
    if (isXml(page)) {
        return path + " is XML, and Ocelot has no XML parser yet";
    }
    const std::expected<platform::MappedFile, platform::FileError> file = platform::MappedFile::open(page);
    // An empty file maps nothing, but is a page all the same: no bytes.
    std::span<const std::uint8_t> bytes;
    if (file) {
        bytes = file->bytes();
    } else if (file.error() != platform::FileError::Empty) {
        return "Could not read " + path + ": " + std::string(describe(file.error()));
    }
    // Chrome's --dump-dom runs scripts and parses noscript as text.
    const html::SniffOptions sniffing{.transportEncoding = std::nullopt,
                                      .fallback = settings.fallbackEncoding,
                                      .scripting = false,
                                      .wholeLocalFile = true};
    if (viewSource) {
        html::buildSourceDocument(html::decodeDocumentBytes(bytes, sniffing), document);
    } else {
        html::parseDocumentBytes(bytes, document, sniffing);
    }
    return std::nullopt;
}

} // namespace app
