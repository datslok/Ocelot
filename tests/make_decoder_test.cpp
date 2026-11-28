#include "test.h"

#include "encoding/make_decoder.h"
#include "encoding/replacement_decoder.h"
#include "encoding/x_user_defined_decoder.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Getting a decoder for each encoding, the spec's decode, and the two decoders without tables: x-user-defined and
// replacement.

namespace {

using encoding::Encoding;

constexpr char16_t replacement = 0xFFFD;

std::vector<std::uint8_t> bytesOf(std::string_view text) {
    return {text.begin(), text.end()};
}

} // namespace

TEST(everyEncodingHasADecoder) {
    for (std::size_t value = 0; value < encoding::encodingCount; ++value) {
        CHECK(encoding::makeDecoder(static_cast<Encoding>(value)) != nullptr);
    }
}

// The decoder named is the one built: the same bytes come out differently in each.
TEST(eachEncodingGetsItsOwnDecoder) {
    const std::vector<std::uint8_t> bytes = bytesOf("\xC3\xA9");
    CHECK_EQUAL(encoding::decode(bytes, Encoding::utf8), std::u16string(1, char16_t{0xE9}));
    CHECK_EQUAL(encoding::decode(bytes, Encoding::windows1252), (std::u16string{0xC3, 0xA9}));
    CHECK_EQUAL(encoding::decode(bytes, Encoding::utf16le), std::u16string(1, char16_t{0xA9C3}));
    CHECK_EQUAL(encoding::decode(bytes, Encoding::utf16be), std::u16string(1, char16_t{0xC3A9}));
    CHECK_EQUAL(encoding::decode(bytes, Encoding::xUserDefined), (std::u16string{0xF7C3, 0xF7A9}));
    CHECK_EQUAL(encoding::decode(bytes, Encoding::replacement), std::u16string{replacement});
    CHECK_EQUAL(encoding::decode(bytes, Encoding::koi8R), (std::u16string{0x0446, 0x2558}));
}

// Until phase 4 the CJK encodings keep their ASCII and replace every other byte.
TEST(cjkEncodingsKeepAsciiUntilBuilt) {
    for (Encoding cjk : {Encoding::gbk, Encoding::gb18030, Encoding::big5, Encoding::eucJp, Encoding::iso2022Jp,
                         Encoding::shiftJis, Encoding::eucKr}) {
        CHECK_EQUAL(encoding::decode(bytesOf("a\x82\xA0z"), cjk),
                    (std::u16string{u'a', replacement, replacement, u'z'}));
    }
}

// A byte order mark beats the fallback and is dropped; without one the fallback decodes everything.
TEST(decodeLetsAByteOrderMarkWin) {
    CHECK_EQUAL(encoding::decode(bytesOf("\xEF\xBB\xBF\xC3\xA9"), Encoding::windows1252),
                std::u16string(1, char16_t{0xE9}));
    CHECK_EQUAL(encoding::decode(bytesOf(std::string_view("\xFF\xFE" "A\x00", 4)), Encoding::utf8),
                std::u16string(u"A"));
    CHECK_EQUAL(encoding::decode(bytesOf(std::string_view("\xFE\xFF\x00" "A", 4)), Encoding::utf8),
                std::u16string(u"A"));
    CHECK_EQUAL(encoding::decode(bytesOf("\xC3\xA9"), Encoding::windows1252), (std::u16string{0xC3, 0xA9}));
    CHECK_EQUAL(encoding::decode(bytesOf("\xEF\xBB\xBF"), Encoding::replacement), std::u16string());
}

// ASCII as itself, every other byte to U+F780 + byte - 0x80: 0x80 is U+F780, 0xFF is U+F7FF.
TEST(xUserDefinedMapsBytesIntoThePrivateUseArea) {
    encoding::XUserDefinedDecoder decoder;
    std::u16string out;
    decoder.decode(std::vector<std::uint8_t>{0x00, 0x7F, 0x80, 0xFF}, out);
    decoder.finish(out);
    CHECK_EQUAL(out, (std::u16string{0x0000, 0x007F, 0xF780, 0xF7FF}));
}

// One U+FFFD for a stream with bytes, however many chunks they come in; nothing for an empty one.
TEST(replacementGivesOneErrorAStream) {
    encoding::ReplacementDecoder decoder;
    std::u16string out;
    decoder.decode(std::vector<std::uint8_t>{}, out);
    decoder.finish(out);
    CHECK_EQUAL(out, std::u16string());
    decoder.decode(std::vector<std::uint8_t>{}, out);
    decoder.decode(bytesOf("abc"), out);
    decoder.decode(bytesOf("def"), out);
    decoder.finish(out);
    CHECK_EQUAL(out, std::u16string{replacement});
    decoder.finish(out);
    CHECK_EQUAL(out, std::u16string{replacement});
    decoder.decode(bytesOf("g"), out);
    decoder.finish(out);
    CHECK_EQUAL(out, (std::u16string{replacement, replacement}));
}
