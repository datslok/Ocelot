#include "test.h"

#include "html/head_scan.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The head scan (docs/research/LATE_META.md): a page's encoding declaration found by tokenizing as the parser will,
// through the first 1024 bytes and past them while the head is open, as whatwg/html#6962 proposes; html5lib's and
// WPT's cases run it over whole pages (tests/html5lib_encoding_test.cpp).

namespace {

using encoding::Encoding;

std::optional<Encoding> scan(std::string_view text, bool scripting = false) {
    const std::vector<std::uint8_t> bytes(text.begin(), text.end());
    return html::scanHeadForEncoding(bytes, scripting);
}

// A comment long enough to carry what follows it past the first 1024 bytes; comments keep the head open.
const std::string pastTheKilobyte = "<!--" + std::string(1100, 'x') + "-->";

// Spaces up to a byte offset, once markup of a given length is put before them.
std::string spacesTo(std::size_t offset, std::size_t markupLength) {
    return std::string(offset - markupLength, ' ');
}

} // namespace

TEST(headScanFindsAMetaInTheFirstKilobyte) {
    CHECK(scan("<meta charset=koi8-r>") == Encoding::koi8R);
    CHECK(scan("<!DOCTYPE html><html><head><title>t</title><meta charset=\"iso-8859-2\">") == Encoding::iso8859_2);
    CHECK(scan("<p>hello</p>") == std::nullopt);
    CHECK(scan("") == std::nullopt);
}

// Past the first 1024 bytes, for as long as the tree builder would stay in the head.
TEST(headScanLooksPastTheKilobyteWhileTheHeadIsOpen) {
    CHECK(scan(pastTheKilobyte + "<meta charset=koi8-r>") == Encoding::koi8R);
    CHECK(
        scan(
            "<html><head>" + pastTheKilobyte +
            "<title>t</title><link rel=x><style>p{}</style>" "<script>x</script><base href=y><meta name=a>\n\t " "<me" "t" "a" " char" "set=" "koi8-" "r" ">") ==
        Encoding::koi8R);
    // Bytes of any value inside the head's elements: only ASCII makes markup.
    CHECK(scan("<title>\xE6\xFE</title>" + pastTheKilobyte + "<meta charset=koi8-r>") == Encoding::koi8R);
}

// What has the tree builder leave the head: a tag it cannot hold, text other than spaces, four end tags.
TEST(headScanStopsPastTheKilobyteOnceTheHeadEnds) {
    const std::string meta = "<meta charset=koi8-r>";
    CHECK(scan("<p>" + pastTheKilobyte + meta) == std::nullopt);
    CHECK(scan("text" + pastTheKilobyte + meta) == std::nullopt);
    CHECK(scan("</head>" + pastTheKilobyte + meta) == std::nullopt);
    CHECK(scan("</body>" + pastTheKilobyte + meta) == std::nullopt);
    CHECK(scan("</html>" + pastTheKilobyte + meta) == std::nullopt);
    CHECK(scan("</br>" + pastTheKilobyte + meta) == std::nullopt);
    // A name the tree builder does not know is a tag the head cannot hold; text after a title's is the page's.
    CHECK(scan("<custom-tag>" + pastTheKilobyte + meta) == std::nullopt);
    CHECK(scan("<title>t</title>text" + pastTheKilobyte + meta) == std::nullopt);
    // Any other end tag is ignored in the head.
    CHECK(scan("</div></title>" + pastTheKilobyte + meta) == Encoding::koi8R);
}

// Within the first 1024 bytes every tag counts, after the head too: a meta starting at byte 1023 does, at 1024 not.
TEST(headScanLooksAtEveryTagStartingInTheKilobyte) {
    const std::string head = "</head>";
    const std::string meta = "<meta charset=koi8-r>";
    CHECK(scan(head + spacesTo(1023, head.size()) + meta) == Encoding::koi8R);
    CHECK(scan(head + spacesTo(1024, head.size()) + meta) == std::nullopt);
    CHECK(scan("<body><p>text</p>" + meta) == Encoding::koi8R);
}

// The limit counts the page's bytes, before CR LF becomes one LF.
TEST(headScanCountsCarriageReturnLineFeedAsTwoBytes) {
    const std::string head = "</head>\r\n";
    const std::string meta = "<meta charset=koi8-r>";
    CHECK(scan(head + spacesTo(1023, head.size()) + meta) == Encoding::koi8R);
    CHECK(scan(head + spacesTo(1024, head.size()) + meta) == std::nullopt);
}

// The tree builder switches the tokenizer for these elements, so a meta inside them is text.
TEST(headScanReadsTextElementsAsText) {
    const std::string meta = "<meta charset=koi8-r>";
    for (const std::string_view name :
         {"title", "textarea", "style", "xmp", "iframe", "noembed", "noframes", "script"}) {
        const std::string element = "<" + std::string(name) + ">" + meta + "</" + std::string(name) + ">";
        CHECK(scan(element) == std::nullopt);
        CHECK(scan(element + meta) == Encoding::koi8R);
    }
    CHECK(scan("<plaintext>" + meta) == std::nullopt);
    CHECK(scan("<!-- " + meta + " -->") == std::nullopt);
}

// A template ends the scan past the first 1024 bytes, as leaving the head does; within them its meta counts.
TEST(headScanStopsPastTheKilobyteAtATemplate) {
    const std::string meta = "<meta charset=koi8-r>";
    CHECK(scan("<template></template>" + pastTheKilobyte + meta) == std::nullopt);
    CHECK(scan("<template>" + meta + "</template>") == Encoding::koi8R);
}

// With scripting, noscript's contents are text; without, the head holds a noscript of its own rules.
TEST(headScanFollowsNoscriptInTheHead) {
    const std::string meta = "<meta charset=koi8-r>";
    CHECK(scan("<noscript>" + meta + "</noscript>", true) == std::nullopt);
    CHECK(scan("<noscript>" + meta + "</noscript>", false) == Encoding::koi8R);
    // In head noscript: link and style stay in it, its end tag goes back to the head.
    CHECK(scan("<noscript><link><style></style></noscript>" + pastTheKilobyte + meta) == Encoding::koi8R);
    // A tag the head can hold leaves the noscript but not the head; one it cannot leaves both.
    CHECK(scan("<noscript><title>t</title>" + pastTheKilobyte + meta) == Encoding::koi8R);
    CHECK(scan("<noscript><p>" + pastTheKilobyte + meta) == std::nullopt);
    // A link stays in the noscript, which ignores </head>; its end tag goes back to the head, where </head> leaves it.
    CHECK(scan("<noscript><link></head>" + pastTheKilobyte + meta) == Encoding::koi8R);
    CHECK(scan("<noscript></noscript></head>" + pastTheKilobyte + meta) == std::nullopt);
    // In head noscript, </br> leaves the head and other end tags are ignored.
    CHECK(scan("<noscript></head>" + pastTheKilobyte + meta) == Encoding::koi8R);
    CHECK(scan("<noscript></br>" + pastTheKilobyte + meta) == std::nullopt);
}

// The frameset modes ignore a meta.
TEST(headScanIgnoresAMetaInAFrameset) {
    CHECK(scan("<frameset><meta charset=koi8-r>") == std::nullopt);
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inhead, a start tag "meta": charset, else
// http-equiv Content-Type with a content attribute; a meta naming no encoding leaves the scan going.
TEST(headScanReadsTheMetaAsTheTreeBuilderWill) {
    CHECK(scan("<meta http-equiv=Content-Type content=\"text/html; charset=koi8-r\">") == Encoding::koi8R);
    CHECK(scan("<meta HTTP-EQUIV=content-type content='text/html;charset=koi8-r'>") == Encoding::koi8R);
    CHECK(scan("<meta content=\"text/html; charset=koi8-r\">") == std::nullopt);
    CHECK(scan("<meta http-equiv=refresh content=\"text/html; charset=koi8-r\">") == std::nullopt);
    CHECK(scan("<meta charset=bogus><meta charset=koi8-r>") == Encoding::koi8R);
    CHECK(scan("<meta charset=koi8-r http-equiv=content-type content=\"charset=utf-8\">") == Encoding::koi8R);
    CHECK(scan("<meta charset=bogus http-equiv=content-type content=\"charset=koi8-r\">") == Encoding::koi8R);
    // Duplicate attributes: the tokenizer keeps the first.
    CHECK(scan("<meta charset=koi8-r charset=utf-8>") == Encoding::koi8R);
    // Character references are the tokenizer's, as in the parser; one past ASCII names no encoding.
    CHECK(scan("<meta charset=\"koi8&#x2D;r\">") == Encoding::koi8R);
    CHECK(scan("<meta charset=\"koi8-r&#x416;\">") == std::nullopt);
}

// As the prescan and the tree builder's change the encoding: a page declaring UTF-16 in ASCII bytes is not in it.
TEST(headScanMapsUtf16AndXUserDefined) {
    CHECK(scan("<meta charset=utf-16le>") == Encoding::utf8);
    CHECK(scan("<meta charset=utf-16be>") == Encoding::utf8);
    CHECK(scan("<meta charset=x-user-defined>") == Encoding::windows1252);
}

// The bytes running out inside a tag end the scan with nothing.
TEST(headScanEndsWithTheBytes) {
    CHECK(scan("<meta charset=koi8-r") == std::nullopt);
    CHECK(scan("<meta charset=\"koi8-r") == std::nullopt);
}
