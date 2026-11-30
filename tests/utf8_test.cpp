#include "test.h"

#include "base/utf8.h"

#include <stdexcept>
#include <string>

// The UTF-8 encoder; the decoder's tests are in tests/utf8_decoder_test.cpp.

namespace {

bool encodeThrows(char32_t codePoint) {
    std::string out;
    try {
        base::appendUtf8(codePoint, out);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

} // namespace

TEST(encodingWritesEachLength) {
    CHECK_EQUAL(base::encodeUtf8(U"a\u00E9\u20AC\U0001F406"), std::string("a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x90\x86"));
    CHECK_EQUAL(base::encodeUtf8(U"\u007F\u0080\u07FF\u0800\uFFFF\U00010000\U0010FFFF"),
                std::string("\x7F\xC2\x80\xDF\xBF\xE0\xA0\x80\xEF\xBF\xBF\xF0\x90\x80\x80\xF4\x8F\xBF\xBF"));
}

TEST(encodingASurrogateOrPastTheEndThrows) {
    CHECK(encodeThrows(0xD800));
    CHECK(encodeThrows(0xDFFF));
    CHECK(encodeThrows(0x110000));
    CHECK(!encodeThrows(0xD7FF));
    CHECK(!encodeThrows(0xE000));
}

TEST(encodingUtf16JoinsPairsAndReplacesLoneSurrogates) {
    const std::u16string text = {u'a', char16_t{0xE9}, char16_t{0xD835}, char16_t{0xDD6B}};
    CHECK_EQUAL(base::encodeUtf8(std::u16string_view(text)), "a\xC3\xA9\xF0\x9D\x95\xAB");
    const std::u16string loneHalves = {char16_t{0xD835}, u'x', char16_t{0xDD6B}};
    CHECK_EQUAL(base::encodeUtf8(std::u16string_view(loneHalves)), "\xEF\xBF\xBDx\xEF\xBF\xBD");
}
