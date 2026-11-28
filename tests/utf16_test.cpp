#include "test.h"

#include "base/utf16.h"

#include <string>
#include <string_view>

// Reading code points from UTF-16: a pair of surrogates is one code point, a surrogate alone is itself.

namespace {

base::CodePointRead readAt(std::u16string_view text, std::size_t position) {
    return base::codePointAt(text, position);
}

} // namespace

TEST(utf16ReadsBmpCharacters) {
    CHECK(readAt(u"A", 0) == (base::CodePointRead{.codePoint = U'A', .length = 1}));
    CHECK(readAt(u"\uFFFF", 0) == (base::CodePointRead{.codePoint = 0xFFFF, .length = 1}));
}

// U+10000 and U+10FFFF, the first and last code points past the BMP, each from a pair.
TEST(utf16JoinsSurrogatePairs) {
    CHECK(readAt(u"\U00010000", 0) == (base::CodePointRead{.codePoint = 0x10000, .length = 2}));
    CHECK(readAt(u"\U0010FFFF", 0) == (base::CodePointRead{.codePoint = 0x10FFFF, .length = 2}));
    CHECK(readAt(u"a\U0001F600", 1) == (base::CodePointRead{.codePoint = 0x1F600, .length = 2}));
}

TEST(utf16TellsSurrogates) {
    CHECK(!base::isSurrogate(0xD7FF));
    CHECK(base::isSurrogate(0xD800));
    CHECK(base::isSurrogate(0xDFFF));
    CHECK(!base::isSurrogate(0xE000));
    CHECK(!base::isSurrogate(0x1D800));
}

// A high surrogate last or before anything but a low one, and a low one alone, each read as itself.
TEST(utf16ReadsLoneSurrogatesAsThemselves) {
    const char16_t highLast[] = {u'a', 0xD83D};
    CHECK(base::codePointAt(highLast, 1) == (base::CodePointRead{.codePoint = 0xD83D, .length = 1}));
    const char16_t highThenLetter[] = {0xD83D, u'a'};
    CHECK(base::codePointAt(highThenLetter, 0) == (base::CodePointRead{.codePoint = 0xD83D, .length = 1}));
    const char16_t highThenHigh[] = {0xDBFF, 0xD800};
    CHECK(base::codePointAt(highThenHigh, 0) == (base::CodePointRead{.codePoint = 0xDBFF, .length = 1}));
    const char16_t lowAlone[] = {0xDC00, 0xDFFF};
    CHECK(base::codePointAt(lowAlone, 0) == (base::CodePointRead{.codePoint = 0xDC00, .length = 1}));
    CHECK(base::codePointAt(lowAlone, 1) == (base::CodePointRead{.codePoint = 0xDFFF, .length = 1}));
}

// Writing is the reverse of reading: U+FFFF is still one unit, U+10000 and U+10FFFF the first and last pairs.
TEST(utf16WritesUnitsAndPairs) {
    std::u16string out;
    for (char32_t codePoint : {U'A', char32_t{0xFFFF}, char32_t{0x10000}, char32_t{0x1F600}, char32_t{0x10FFFF}}) {
        base::appendUtf16(codePoint, out);
    }
    CHECK_EQUAL(out, std::u16string(u"A\uFFFF\U00010000\U0001F600\U0010FFFF"));
}
