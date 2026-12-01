#include "test.h"

#include "base/utf16.h"
#include "base/utf8.h"
#include "encoding/utf8_decoder.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

// Test bytes are written as string literals ("\xE2\x82\xAC"); this copies them into the decoder's byte type.
std::vector<std::uint8_t> bytesOf(std::string_view text) {
    return {text.begin(), text.end()};
}

std::u16string decode(std::string_view text) {
    return encoding::utf8DecodeWithoutBom(bytesOf(text));
}

} // namespace

TEST(asciiDecodesToItself) {
    CHECK_EQUAL(decode("Hello, <b>"), std::u16string(u"Hello, <b>"));
    CHECK_EQUAL(decode(""), std::u16string(u""));
}

// Each length's first and last character; past U+FFFF a character is a surrogate pair in UTF-16.
TEST(eachLengthDecodesAtItsEdges) {
    CHECK_EQUAL(decode("\x7F"), std::u16string(u"\u007F"));
    CHECK_EQUAL(decode("\xC2\x80"), std::u16string(u"\u0080"));
    CHECK_EQUAL(decode("\xDF\xBF"), std::u16string(u"\u07FF"));
    CHECK_EQUAL(decode("\xE0\xA0\x80"), std::u16string(u"\u0800"));
    CHECK_EQUAL(decode("\xEF\xBF\xBF"), std::u16string(u"\uFFFF"));
    CHECK_EQUAL(decode("\xF0\x90\x80\x80"), std::u16string(u"\U00010000"));
    CHECK_EQUAL(decode("\xF4\x8F\xBF\xBF"), std::u16string(u"\U0010FFFF"));
}

TEST(mixedTextDecodes) {
    CHECK_EQUAL(decode("caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x90\x86"), std::u16string(u"caf\u00E9 \u20AC \U0001F406"));
}

TEST(bytesThatNeverStartASequenceAreEachReplaced) {
    CHECK_EQUAL(decode("\x80"), std::u16string(u"\uFFFD"));
    CHECK_EQUAL(decode("\xBF"), std::u16string(u"\uFFFD"));
    CHECK_EQUAL(decode("\xC0\xC1"), std::u16string(u"\uFFFD\uFFFD"));
    CHECK_EQUAL(decode("\xF5\xFF"), std::u16string(u"\uFFFD\uFFFD"));
}

// Overlong forms spell a character with more bytes than needed (C0 AF would be '/'); the spec rejects them at the
// second byte, so each byte left over is its own U+FFFD.
TEST(overlongFormsAreReplaced) {
    CHECK_EQUAL(decode("\xC0\xAF"), std::u16string(u"\uFFFD\uFFFD"));
    CHECK_EQUAL(decode("\xE0\x80\xAF"), std::u16string(u"\uFFFD\uFFFD\uFFFD"));
    CHECK_EQUAL(decode("\xF0\x80\x80\xAF"), std::u16string(u"\uFFFD\uFFFD\uFFFD\uFFFD"));
}

TEST(surrogatesAndValuesPastTheEndAreReplaced) {
    CHECK_EQUAL(decode("\xED\xA0\x80"), std::u16string(u"\uFFFD\uFFFD\uFFFD"));
    CHECK_EQUAL(decode("\xED\x9F\xBF"), std::u16string(u"\uD7FF"));
    CHECK_EQUAL(decode("\xF4\x90\x80\x80"), std::u16string(u"\uFFFD\uFFFD\uFFFD\uFFFD"));
}

// The byte that broke a sequence is read again: it may start the next character.
TEST(theBreakingByteIsReadAgain) {
    CHECK_EQUAL(decode("\xE2\x82" "a"), std::u16string(u"\uFFFDa"));
    CHECK_EQUAL(decode("\xE2\xC3\xA9"), std::u16string(u"\uFFFD\u00E9"));
}

// The example in the Unicode Standard, chapter 3, "U+FFFD Substitution of Maximal Subparts".
TEST(theUnicodeStandardsExample) {
    CHECK_EQUAL(decode("\x61\xF1\x80\x80\xE1\x80\xC2\x62\x80\x63\x80\xBF\x64"),
                std::u16string(u"a\uFFFD\uFFFD\uFFFDb\uFFFDc\uFFFD\uFFFDd"));
}

TEST(aSequenceSplitAcrossChunksDecodesWhole) {
    encoding::Utf8Decoder decoder;
    std::u16string out;
    decoder.decode(bytesOf("a\xF0\x9F"), out);
    CHECK_EQUAL(out, std::u16string(u"a"));
    decoder.decode(bytesOf("\x90"), out);
    decoder.decode(bytesOf("\x86z"), out);
    decoder.finish(out);
    CHECK_EQUAL(out, std::u16string(u"a\U0001F406z"));
}

TEST(aSequenceOpenAtTheEndIsOneReplacement) {
    CHECK_EQUAL(decode("a\xF0\x9F\x90"), std::u16string(u"a\uFFFD"));
    CHECK_EQUAL(decode("\xC3"), std::u16string(u"\uFFFD"));
}

TEST(aDecoderIsReusableAfterFinish) {
    encoding::Utf8Decoder decoder;
    std::u16string out;
    decoder.decode(bytesOf("\xE2\x82"), out);
    decoder.finish(out);
    decoder.decode(bytesOf("\xAC"), out);
    decoder.finish(out);
    CHECK_EQUAL(out, std::u16string(u"\uFFFD\uFFFD"));
}

// "UTF-8 decode" drops one leading byte order mark; "without BOM" keeps it as U+FEFF. A second mark is text.
TEST(utf8DecodeDropsOneByteOrderMark) {
    const std::vector<std::uint8_t> twoMarks = bytesOf("\xEF\xBB\xBF\xEF\xBB\xBF" "a");
    CHECK_EQUAL(encoding::utf8Decode(twoMarks), std::u16string(u"\uFEFFa"));
    CHECK_EQUAL(encoding::utf8DecodeWithoutBom(twoMarks), std::u16string(u"\uFEFF\uFEFFa"));
    CHECK_EQUAL(encoding::utf8Decode(bytesOf("\xEF\xBB")), std::u16string(u"\uFFFD"));
    CHECK_EQUAL(encoding::utf8Decode(bytesOf("\xFF\xFE" "a")), std::u16string(u"\uFFFD\uFFFDa"));
}

// Every one of the 1,112,064 scalar values survives encoding to UTF-8 and decoding to UTF-16.
TEST(everyCodePointRoundTrips) {
    std::u32string all;
    std::u16string expected;
    for (char32_t codePoint = 0; codePoint <= 0x10FFFF; ++codePoint) {
        if (!base::isSurrogate(codePoint)) {
            all.push_back(codePoint);
            base::appendUtf16(codePoint, expected);
        }
    }
    const std::string encoded = base::encodeUtf8(all);
    const std::u16string decoded = encoding::utf8DecodeWithoutBom(bytesOf(encoded));
    REQUIRE_EQUAL(decoded.size(), expected.size());
    CHECK(decoded == expected);
}

// A whole local file with no declaration is UTF-8 when it decodes without one error (html/encoding_sniffing.h).
TEST(isUtf8FindsAnyDecodingError) {
    CHECK(encoding::isUtf8(bytesOf("")));
    CHECK(encoding::isUtf8(bytesOf("plain ASCII")));
    CHECK(encoding::isUtf8(bytesOf("caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80")));
    CHECK(!encoding::isUtf8(bytesOf("caf\xE9")));
    CHECK(!encoding::isUtf8(bytesOf("\x80")));
    CHECK(!encoding::isUtf8(bytesOf("\xE0\x80\x80")));
    CHECK(!encoding::isUtf8(bytesOf("\xED\xA0\x80")));
    CHECK(!encoding::isUtf8(bytesOf("\xF4\x90\x80\x80")));
    // A sequence the end cuts short is an error too.
    CHECK(!encoding::isUtf8(bytesOf("caf\xC3")));
}
