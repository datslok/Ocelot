#include "test.h"

#include "html/meta_charset.h"

#include <optional>
#include <string_view>

// The algorithm for extracting a character encoding from a meta element's content attribute
// (https://html.spec.whatwg.org/multipage/urls-and-fetching.html#algorithm-for-extracting-a-character-encoding-from-a-meta-element).

namespace {

using encoding::Encoding;

std::optional<Encoding> extract(std::string_view content) {
    return html::extractEncodingFromMeta(content);
}

} // namespace

TEST(metaContentNamesItsCharset) {
    CHECK(extract("text/html; charset=iso-8859-2") == Encoding::iso8859_2);
    CHECK(extract("text/html;charset=UTF-8") == Encoding::utf8);
    CHECK(extract("CHARSET=koi8-r") == Encoding::koi8R);
    CHECK(extract("charset = \t utf-8") == Encoding::utf8);
}

// Single and double quotes both, up to the matching one; unquoted up to whitespace or ';'.
TEST(metaContentQuotesAndEnds) {
    CHECK(extract("charset=\"iso-8859-2\"") == Encoding::iso8859_2);
    CHECK(extract("charset='iso-8859-2'; x") == Encoding::iso8859_2);
    CHECK(extract("charset=\"utf-8' \"") == std::nullopt);
    CHECK(extract("charset=utf-8;foo") == Encoding::utf8);
    CHECK(extract("charset=utf-8 foo") == Encoding::utf8);
}

TEST(metaContentWithoutAnEncodingIsNothing) {
    CHECK(extract("") == std::nullopt);
    CHECK(extract("text/html") == std::nullopt);
    CHECK(extract("charset=") == std::nullopt);
    CHECK(extract("charset=  ") == std::nullopt);
    CHECK(extract("charset=\"utf-8") == std::nullopt);
    CHECK(extract("charset='utf-8") == std::nullopt);
    CHECK(extract("charset=nonsense") == std::nullopt);
    CHECK(extract("charse") == std::nullopt);
}

// A "charset" without '=' after it is passed over, and the search goes on from there.
TEST(metaContentLooksPastACharsetWithoutEquals) {
    CHECK(extract("charset; charset=utf-8") == Encoding::utf8);
    CHECK(extract("xcharsetx charset=koi8-u") == Encoding::koi8U);
    CHECK(extract("charsetcharset=utf-8") == Encoding::utf8);
}

// Unlike HTTP, no backslash escapes: the backslash is part of the label, which then names nothing.
TEST(metaContentHasNoEscapes) {
    CHECK(extract("charset=\"utf\\-8\"") == std::nullopt);
}
