#include "test.h"

#include "encoding/utf16_decoder.h"

#include <cstdint>
#include <string>
#include <vector>

// The shared UTF-16 decoder (https://encoding.spec.whatwg.org/#shared-utf-16-decoder), big- and little-endian.

namespace {

constexpr char16_t replacement = 0xFFFD;

// The code units as bytes in the given order.
std::vector<std::uint8_t> bytesOf(std::u16string_view units, bool isBigEndian) {
    std::vector<std::uint8_t> bytes;
    for (char16_t unit : units) {
        const auto high = static_cast<std::uint8_t>(unit >> 8);
        const auto low = static_cast<std::uint8_t>(unit & 0xFF);
        bytes.push_back(isBigEndian ? high : low);
        bytes.push_back(isBigEndian ? low : high);
    }
    return bytes;
}

std::u16string decode(const std::vector<std::uint8_t>& bytes, bool isBigEndian) {
    encoding::Utf16Decoder decoder(isBigEndian);
    std::u16string out;
    decoder.decode(bytes, out);
    decoder.finish(out);
    return out;
}

} // namespace

TEST(utf16DecodesBothByteOrders) {
    const std::u16string text = u"A\U000000E9\U00004E2D\U0001F600z";
    CHECK_EQUAL(decode(bytesOf(text, true), true), text);
    CHECK_EQUAL(decode(bytesOf(text, false), false), text);
    CHECK_EQUAL(decode({0x00, 0x41}, true), std::u16string(u"A"));
    CHECK_EQUAL(decode({0x00, 0x41}, false), std::u16string(1, char16_t{0x4100}));
}

// A pair split at every byte across two chunks still decodes whole.
TEST(utf16ASplitPairDecodesWhole) {
    const std::vector<std::uint8_t> bytes = bytesOf(u"a\U0001F600b", false);
    for (std::size_t split = 0; split <= bytes.size(); ++split) {
        encoding::Utf16Decoder decoder(false);
        std::u16string out;
        decoder.decode(std::span(bytes).first(split), out);
        decoder.decode(std::span(bytes).subspan(split), out);
        decoder.finish(out);
        CHECK_EQUAL(out, std::u16string(u"a\U0001F600b"));
    }
}

// A leading surrogate followed by anything but a trailing one is U+FFFD, and that unit is read again.
TEST(utf16ALeadingSurrogateAloneIsReplaced) {
    const std::u16string leadThenA = {char16_t{0xD83D}, u'A'};
    CHECK_EQUAL(decode(bytesOf(leadThenA, true), true), (std::u16string{replacement, u'A'}));
    const std::u16string twoLeads = {char16_t{0xD83D}, char16_t{0xD83D}, char16_t{0xDE00}};
    CHECK_EQUAL(decode(bytesOf(twoLeads, true), true), (std::u16string{replacement, 0xD83D, 0xDE00}));
}

TEST(utf16ATrailingSurrogateAloneIsReplaced) {
    const std::u16string trailFirst = {char16_t{0xDE00}, u'A'};
    CHECK_EQUAL(decode(bytesOf(trailFirst, false), false), (std::u16string{replacement, u'A'}));
}

// At the end, an odd byte or a leading surrogate still waiting is one U+FFFD; both together are still one.
TEST(utf16WhatIsOpenAtTheEndIsOneReplacement) {
    CHECK_EQUAL(decode({0x41, 0x00, 0x42}, false), (std::u16string{u'A', replacement}));
    CHECK_EQUAL(decode(bytesOf(std::u16string{u'A', char16_t{0xD83D}}, false), false),
                (std::u16string{u'A', replacement}));
    std::vector<std::uint8_t> leadAndOdd = bytesOf(std::u16string{char16_t{0xD83D}}, false);
    leadAndOdd.push_back(0x00);
    CHECK_EQUAL(decode(leadAndOdd, false), (std::u16string{replacement}));
    CHECK_EQUAL(decode({}, false), std::u16string());
}

TEST(utf16DecoderIsReusableAfterFinish) {
    encoding::Utf16Decoder decoder(true);
    std::u16string out;
    decoder.decode(std::vector<std::uint8_t>{0xD8}, out);
    decoder.finish(out);
    decoder.decode(std::vector<std::uint8_t>{0x00, 0x41}, out);
    decoder.finish(out);
    CHECK_EQUAL(out, (std::u16string{replacement, u'A'}));
}
