#include "test.h"

#include "base/utf8.h"
#include "dom/document.h"
#include "dom/tree_printer.h"
#include "html/tree_builder.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// A document from its bytes (docs/research/HEADLESS_DOM.md): sniffed, decoded in chunks, parsed; the way in for
// --headless. Bytes are written as string literals ("caf\xC3\xA9"), trees in the tests' format, in UTF-8.

namespace {

using encoding::Encoding;
using html::Confidence;

struct Parsed {
    std::string tree;
    html::SniffedEncoding encoding;
};

Parsed parse(std::string_view text, bool wholeLocalFile = true) {
    const std::vector<std::uint8_t> bytes(text.begin(), text.end());
    dom::Document document;
    const html::SniffedEncoding used = html::parseDocumentBytes(bytes, document,
                                                                {.transportEncoding = std::nullopt,
                                                                 .fallback = Encoding::windows1252,
                                                                 .scripting = false,
                                                                 .wholeLocalFile = wholeLocalFile});
    return {.tree = dom::printTree(document), .encoding = used};
}

// The tree of a page that is only text, the text in UTF-8.
std::string treeOfText(std::string_view text) {
    return "| <html>\n|   <head>\n|   <body>\n|     \"" + std::string(text) + "\"\n";
}

html::SniffedEncoding sniffed(Encoding encoding, Confidence confidence) {
    return {.encoding = encoding, .confidence = confidence};
}

} // namespace

// https://encoding.spec.whatwg.org/#decode, steps 1 and 2: the byte order mark decides and is dropped, never text.
TEST(parsingBytesDropsTheByteOrderMark) {
    const Parsed parsed = parse("\xEF\xBB\xBF" "caf\xC3\xA9");
    CHECK_EQUAL(parsed.tree, treeOfText("caf\xC3\xA9"));
    CHECK(parsed.encoding == sniffed(Encoding::utf8, Confidence::certain));
}

// The head scan's meta decodes the page, and the tree builder's meta step then makes it certain.
TEST(parsingBytesDecodesWithTheMetasEncoding) {
    const Parsed parsed = parse("<meta charset=koi8-r>\xC1");
    CHECK_EQUAL(parsed.tree, R"(| <html>
|   <head>
|     <meta>
|       charset="koi8-r"
|   <body>
|     ")" "\xD0\xB0" R"("
)");
    CHECK(parsed.encoding == sniffed(Encoding::koi8R, Confidence::certain));
}

// With nothing declared, a whole local file that is valid UTF-8 reads as UTF-8; other bytes get the fallback.
TEST(parsingBytesReadsAValidUtf8LocalFileAsUtf8) {
    const Parsed local = parse("caf\xC3\xA9");
    CHECK_EQUAL(local.tree, treeOfText("caf\xC3\xA9"));
    CHECK(local.encoding == sniffed(Encoding::utf8, Confidence::tentative));
    const Parsed notLocal = parse("caf\xC3\xA9", false);
    CHECK_EQUAL(notLocal.tree, treeOfText("caf\xC3\x83\xC2\xA9"));
    CHECK(notLocal.encoding == sniffed(Encoding::windows1252, Confidence::tentative));
    const Parsed invalid = parse("caf\xE9");
    CHECK_EQUAL(invalid.tree, treeOfText("caf\xC3\xA9"));
    CHECK(invalid.encoding == sniffed(Encoding::windows1252, Confidence::tentative));
}

// Decoding goes a chunk at a time; a character whose bytes straddle two chunks decodes whole, in one text node.
TEST(parsingBytesJoinsACharacterSplitAcrossChunks) {
    const std::string before(html::decodeChunkLength - 1, 'a');
    const Parsed parsed = parse(before + "\xC3\xA9" + "z");
    CHECK_EQUAL(parsed.tree, treeOfText(before + "\xC3\xA9" + "z"));
}

namespace {

// The bytes decoded whole, as view-source reads them, in UTF-8.
std::string decoded(std::string_view text) {
    const std::vector<std::uint8_t> bytes(text.begin(), text.end());
    return base::encodeUtf8(html::decodeDocumentBytes(bytes, {.transportEncoding = std::nullopt,
                                                              .fallback = Encoding::windows1252,
                                                              .scripting = false,
                                                              .wholeLocalFile = true}));
}

} // namespace

// View source shows what the parser saw (docs/research/VIEW_SOURCE.md): the same sniffing, the byte order mark
// dropped, the meta's encoding, the fallback, and a character split across chunks whole.
TEST(decodingBytesMatchesParsing) {
    CHECK_EQUAL(decoded("\xEF\xBB\xBF" "caf\xC3\xA9"), "caf\xC3\xA9");
    CHECK_EQUAL(decoded("<meta charset=koi8-r>\xC1"), "<meta charset=koi8-r>\xD0\xB0");
    CHECK_EQUAL(decoded("caf\xE9"), "caf\xC3\xA9");
    const std::string before(html::decodeChunkLength - 1, 'a');
    CHECK_EQUAL(decoded(before + "\xC3\xA9" + "z"), before + "\xC3\xA9" + "z");
}
