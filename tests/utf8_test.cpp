#include "test.h"

#include "base/utf8.h"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

// Test bytes are written as string literals ("\xE2\x82\xAC"); this copies them into the decoder's byte type.
std::vector<std::uint8_t> bytesOf(std::string_view text) {
    return {text.begin(), text.end()};
}

std::u32string decode(std::string_view text) {
    return base::decodeUtf8(bytesOf(text));
}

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

TEST(asciiDecodesToItself) {
    CHECK_EQUAL(decode("Hello, <b>"), std::u32string(U"Hello, <b>"));
    CHECK_EQUAL(decode(""), std::u32string(U""));
}

TEST(eachLengthDecodesAtItsEdges) {
    CHECK_EQUAL(decode("\x7F"), std::u32string(U"\u007F"));
    CHECK_EQUAL(decode("\xC2\x80"), std::u32string(U"\u0080"));
    CHECK_EQUAL(decode("\xDF\xBF"), std::u32string(U"\u07FF"));
    CHECK_EQUAL(decode("\xE0\xA0\x80"), std::u32string(U"\u0800"));
    CHECK_EQUAL(decode("\xEF\xBF\xBF"), std::u32string(U"\uFFFF"));
    CHECK_EQUAL(decode("\xF0\x90\x80\x80"), std::u32string(U"\U00010000"));
    CHECK_EQUAL(decode("\xF4\x8F\xBF\xBF"), std::u32string(U"\U0010FFFF"));
}

TEST(mixedTextDecodes) {
    CHECK_EQUAL(decode("caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x90\x86"), std::u32string(U"caf\u00E9 \u20AC \U0001F406"));
}

TEST(bytesThatNeverStartASequenceAreEachReplaced) {
    CHECK_EQUAL(decode("\x80"), std::u32string(U"\uFFFD"));
    CHECK_EQUAL(decode("\xBF"), std::u32string(U"\uFFFD"));
    CHECK_EQUAL(decode("\xC0\xC1"), std::u32string(U"\uFFFD\uFFFD"));
    CHECK_EQUAL(decode("\xF5\xFF"), std::u32string(U"\uFFFD\uFFFD"));
}

// Overlong forms spell a character with more bytes than needed (C0 AF would be '/'); the spec rejects them at the
// second byte, so each byte left over is its own U+FFFD.
TEST(overlongFormsAreReplaced) {
    CHECK_EQUAL(decode("\xC0\xAF"), std::u32string(U"\uFFFD\uFFFD"));
    CHECK_EQUAL(decode("\xE0\x80\xAF"), std::u32string(U"\uFFFD\uFFFD\uFFFD"));
    CHECK_EQUAL(decode("\xF0\x80\x80\xAF"), std::u32string(U"\uFFFD\uFFFD\uFFFD\uFFFD"));
}

TEST(surrogatesAndValuesPastTheEndAreReplaced) {
    CHECK_EQUAL(decode("\xED\xA0\x80"), std::u32string(U"\uFFFD\uFFFD\uFFFD"));
    CHECK_EQUAL(decode("\xED\x9F\xBF"), std::u32string(U"\uD7FF"));
    CHECK_EQUAL(decode("\xF4\x90\x80\x80"), std::u32string(U"\uFFFD\uFFFD\uFFFD\uFFFD"));
}

// The byte that broke a sequence is read again: it may start the next character.
TEST(theBreakingByteIsReadAgain) {
    CHECK_EQUAL(decode("\xE2\x82" "a"), std::u32string(U"\uFFFDa"));
    CHECK_EQUAL(decode("\xE2\xC3\xA9"), std::u32string(U"\uFFFD\u00E9"));
}

// The example in the Unicode Standard, chapter 3, "U+FFFD Substitution of Maximal Subparts".
TEST(theUnicodeStandardsExample) {
    CHECK_EQUAL(decode("\x61\xF1\x80\x80\xE1\x80\xC2\x62\x80\x63\x80\xBF\x64"),
                std::u32string(U"a\uFFFD\uFFFD\uFFFDb\uFFFDc\uFFFD\uFFFDd"));
}

TEST(aSequenceSplitAcrossChunksDecodesWhole) {
    base::Utf8Decoder decoder;
    std::u32string out;
    decoder.decode(bytesOf("a\xF0\x9F"), out);
    CHECK_EQUAL(out, std::u32string(U"a"));
    decoder.decode(bytesOf("\x90"), out);
    decoder.decode(bytesOf("\x86z"), out);
    decoder.finish(out);
    CHECK_EQUAL(out, std::u32string(U"a\U0001F406z"));
}

TEST(aSequenceOpenAtTheEndIsOneReplacement) {
    CHECK_EQUAL(decode("a\xF0\x9F\x90"), std::u32string(U"a\uFFFD"));
    CHECK_EQUAL(decode("\xC3"), std::u32string(U"\uFFFD"));
}

TEST(aDecoderIsReusableAfterFinish) {
    base::Utf8Decoder decoder;
    std::u32string out;
    decoder.decode(bytesOf("\xE2\x82"), out);
    decoder.finish(out);
    decoder.decode(bytesOf("\xAC"), out);
    decoder.finish(out);
    CHECK_EQUAL(out, std::u32string(U"\uFFFD\uFFFD"));
}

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

// Every one of the 1,112,064 valid code points survives encode then decode.
TEST(everyCodePointRoundTrips) {
    std::u32string all;
    for (char32_t codePoint = 0; codePoint <= 0x10FFFF; ++codePoint) {
        if (codePoint < 0xD800 || codePoint > 0xDFFF) {
            all.push_back(codePoint);
        }
    }
    std::string encoded = base::encodeUtf8(all);
    std::u32string decoded = base::decodeUtf8(bytesOf(encoded));
    REQUIRE_EQUAL(decoded.size(), all.size());
    CHECK(decoded == all);
}
