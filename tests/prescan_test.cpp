#include "test.h"

#include "html/prescan.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

// The prescan (https://html.spec.whatwg.org/multipage/parsing.html#prescan-a-byte-stream-to-determine-its-encoding)
// and get an XML encoding, case by case; html5lib's tests run it over whole pages (tests/html5lib_encoding_test.cpp).

namespace {

using encoding::Encoding;

std::optional<Encoding> scan(std::string_view text) {
    const std::vector<std::uint8_t> bytes(text.begin(), text.end());
    return html::prescan(bytes);
}

} // namespace

TEST(prescanFindsMetaCharset) {
    CHECK(scan("<meta charset=\"iso-8859-2\">") == Encoding::iso8859_2);
    CHECK(scan("<META CHARSET=ISO-8859-2>") == Encoding::iso8859_2);
    CHECK(scan("<meta charset='koi8-r'>") == Encoding::koi8R);
    CHECK(scan("<meta/charset=koi8-r>") == Encoding::koi8R);
    CHECK(scan("<meta\tname=x charset = koi8-r >") == Encoding::koi8R);
    CHECK(scan("<html><head><title>t</title><meta charset=utf-8>") == Encoding::utf8);
    // An '=' before any name is part of the name: here an attribute "=", then charset.
    CHECK(scan("<meta = charset=koi8-r>") == Encoding::koi8R);
}

// "<meta" must be followed by a space or '/'; <metaxyz> is another tag.
TEST(prescanWantsMetaAsAWholeTagName) {
    CHECK(scan("<metax charset=koi8-r>") == std::nullopt);
    CHECK(scan("<meta>") == std::nullopt);
}

// A content charset counts only beside http-equiv="content-type", in any order; a charset attribute needs neither.
TEST(prescanNeedsThePragmaForContent) {
    CHECK(scan("<meta http-equiv=\"Content-Type\" content=\"text/html; charset=koi8-r\">") == Encoding::koi8R);
    CHECK(scan("<meta content=\"text/html; charset=koi8-r\" http-equiv=content-type>") == Encoding::koi8R);
    CHECK(scan("<meta content=\"text/html; charset=koi8-r\">") == std::nullopt);
    CHECK(scan("<meta http-equiv=refresh content=\"charset=koi8-r\">") == std::nullopt);
}

// The first charset wins: a later content does not replace a charset attribute; a charset attribute replaces content.
TEST(prescanTakesTheFirstOfEachAttribute) {
    CHECK(scan("<meta charset=koi8-r charset=utf-8>") == Encoding::koi8R);
    CHECK(scan("<meta charset=koi8-r http-equiv=content-type content=\"charset=utf-8\">") == Encoding::koi8R);
    CHECK(scan("<meta http-equiv=content-type content=\"charset=utf-8\" charset=koi8-r>") == Encoding::koi8R);
    CHECK(scan("<meta content=\"charset=utf-8\" content=\"charset=koi8-r\" http-equiv=content-type>") ==
          Encoding::utf8);
}

// A charset no encoding has is failure: that meta is passed over, and a later one still counts.
TEST(prescanPassesOverAnUnknownCharset) {
    CHECK(scan("<meta charset=nonsense><meta charset=koi8-r>") == Encoding::koi8R);
    CHECK(scan("<meta charset=nonsense>") == std::nullopt);
}

// A document declaring UTF-16 in ASCII bytes is not UTF-16; x-user-defined is read as windows-1252.
TEST(prescanChangesUtf16AndUserDefined) {
    CHECK(scan("<meta charset=utf-16>") == Encoding::utf8);
    CHECK(scan("<meta charset=utf-16be>") == Encoding::utf8);
    CHECK(scan("<meta charset=x-user-defined>") == Encoding::windows1252);
}

// Comments, other tags' attributes, <!...>, </...> and <?...> are skipped whole. A comment's closing dashes may be its
// opening ones ("<!-->" and "<!--->" end at once), and an end tag's attributes are read and dropped like any tag's.
TEST(prescanSkipsWhatHidesAMeta) {
    CHECK(scan("<!-- <meta charset=koi8-r> --><meta charset=utf-8>") == Encoding::utf8);
    CHECK(scan("<!--><meta charset=koi8-r>") == Encoding::koi8R);
    CHECK(scan("<!---><meta charset=koi8-r>-->") == Encoding::koi8R);
    CHECK(scan("<div title='<meta charset=koi8-r>'><meta charset=utf-8>") == Encoding::utf8);
    CHECK(scan("<!DOCTYPE <meta charset=koi8-r>") == std::nullopt);
    CHECK(scan("</x <meta charset=koi8-r>") == std::nullopt);
    CHECK(scan("</ <meta charset=koi8-r>><meta charset=utf-8>") == Encoding::utf8);
    CHECK(scan("<? <meta charset=koi8-r>><meta charset=utf-8>") == Encoding::utf8);
}

// Text the prescan does not parse is read as bytes: a meta inside a script's text still counts.
TEST(prescanDoesNotKnowScripts) {
    CHECK(scan("<script>document.write('<meta charset=\"koi8-r\">')</script>") == Encoding::koi8R);
}

// Bytes ending inside a tag are the spec's abort: no meta was finished, so nothing, but an XML declaration counts.
TEST(prescanEndingMidTagIsNothing) {
    CHECK(scan("<meta charset=\"koi8-r") == std::nullopt);
    CHECK(scan("<meta charset=koi8-r") == std::nullopt);
    CHECK(scan("<!-- <meta charset=koi8-r>") == std::nullopt);
    CHECK(scan("") == std::nullopt);
    CHECK(scan("<?xml version=\"1.0\" encoding=\"koi8-r\"?><meta charset=") == Encoding::koi8R);
}

TEST(prescanFindsUtf16XmlDeclarations) {
    CHECK(scan(std::string_view("<\0?\0x\0", 6)) == Encoding::utf16le);
    CHECK(scan(std::string_view("\0<\0?\0x", 6)) == Encoding::utf16be);
    CHECK(scan(std::string_view("<\0?\0x", 5)) == std::nullopt);
}

TEST(xmlDeclarationNamesAnEncoding) {
    CHECK(scan("<?xml version=\"1.0\" encoding=\"koi8-r\"?>") == Encoding::koi8R);
    CHECK(scan("<?xml encoding = 'KOI8-R'?>") == Encoding::koi8R);
    CHECK(scan("<?xml version=\"1.0\" encoding=\"utf-16\"?>") == Encoding::utf8);
    CHECK(scan("<?xml version=\"1.0\"?>") == std::nullopt);
    CHECK(scan("<?xml version=\"1.0\"?> encoding=\"koi8-r\"") == std::nullopt);
    CHECK(scan("<?xml encoding=\"koi8 -r\"?>") == std::nullopt);
    // Not stripped as "get an encoding" would: any space or control inside the quotes fails.
    CHECK(scan("<?xml encoding=\" koi8-r\"?>") == std::nullopt);
    CHECK(scan("<?xml encoding=koi8-r?>") == std::nullopt);
    CHECK(scan("<?xml encoding=\"koi8-r?>") == std::nullopt);
    CHECK(scan(" <?xml encoding=\"koi8-r\"?>") == std::nullopt);
    CHECK(scan("<?XML encoding=\"koi8-r\"?>") == std::nullopt);
}

// A meta wins over the XML declaration before it: the declaration is read only when the prescan finds nothing.
TEST(metaWinsOverAnXmlDeclaration) {
    CHECK(scan("<?xml encoding=\"koi8-r\"?><meta charset=utf-8>") == Encoding::utf8);
}
