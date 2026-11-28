#include "test.h"

#include "base/ascii.h"
#include "encoding/get_encoding.h"

#include <optional>
#include <string>
#include <string_view>

// "Get an encoding" (https://encoding.spec.whatwg.org/#concept-encoding-get) over the table generated from the spec's
// encodings.json.

namespace {

using encoding::Encoding;

std::optional<Encoding> get(std::string_view label) {
    return encoding::getEncoding(label);
}

} // namespace

TEST(theSpecsTableHasFortyEncodingsAndTheirLabels) {
    CHECK_EQUAL(encoding::encodingCount, std::size_t{40});
    CHECK_EQUAL(encoding::labelCount, std::size_t{228});
}

// The binary search needs the labels in strictly rising order, each in the lowercase form the lookup compares with.
TEST(labelsAreSortedLowercaseAndUnique) {
    for (std::size_t index = 0; index < encoding::labels.size(); ++index) {
        const std::string_view label = encoding::labels[index].label;
        CHECK(index == 0 || encoding::labels[index - 1].label < label);
        for (char character : label) {
            CHECK_EQUAL(character, base::asciiLower(character));
        }
    }
}

TEST(labelsFindTheirEncodings) {
    CHECK(get("utf-8") == Encoding::utf8);
    CHECK(get("unicode-1-1-utf-8") == Encoding::utf8);
    CHECK(get("cp1252") == Encoding::windows1252);
    CHECK(get("x-user-defined") == Encoding::xUserDefined);
    CHECK(get("sjis") == Encoding::shiftJis);
    CHECK(get("866") == Encoding::ibm866);
}

// The spec's traps: Latin-1 and ASCII are windows-1252, "utf-16" is little-endian, and the encodings browsers dropped
// for attacks they allowed decode as replacement.
TEST(labelsThatMeanAnotherEncoding) {
    CHECK(get("iso-8859-1") == Encoding::windows1252);
    CHECK(get("latin1") == Encoding::windows1252);
    CHECK(get("ascii") == Encoding::windows1252);
    CHECK(get("us-ascii") == Encoding::windows1252);
    CHECK(get("utf-16") == Encoding::utf16le);
    CHECK(get("unicode") == Encoding::utf16le);
    CHECK(get("gb2312") == Encoding::gbk);
    CHECK(get("iso-2022-kr") == Encoding::replacement);
    CHECK(get("hz-gb-2312") == Encoding::replacement);
}

TEST(labelsMatchWhateverTheirAsciiCase) {
    CHECK(get("UTF-8") == Encoding::utf8);
    CHECK(get("Windows-1252") == Encoding::windows1252);
    CHECK(get("SHIFT_JIS") == Encoding::shiftJis);
}

// Every label still finds its encoding written in capitals, so the lowering covers every character labels use.
TEST(everyLabelMatchesInCapitals) {
    for (const encoding::Label& entry : encoding::labels) {
        std::string upper;
        for (char character : entry.label) {
            upper += base::asciiUpper(character);
        }
        CHECK(get(upper) == entry.encoding);
    }
}

// ASCII whitespace is TAB, LF, FF, CR and SPACE; vertical tab and no-break space are not, so they stay and fail.
TEST(asciiWhitespaceAroundALabelIsStripped) {
    CHECK(get(" utf8 ") == Encoding::utf8);
    CHECK(get("\t\n\f\r latin1\r\n") == Encoding::windows1252);
    CHECK(!get("\vutf8").has_value());
    CHECK(!get("\xC2\xA0utf8").has_value());
}

TEST(unknownLabelsFail) {
    CHECK(!get("").has_value());
    CHECK(!get("   ").has_value());
    CHECK(!get("utf-7").has_value());
    CHECK(!get("utf-32").has_value());
    CHECK(!get("utf 8").has_value());
    CHECK(!get("utf8x").has_value());
    CHECK(!get("utf").has_value());
    CHECK(!get(std::string_view("utf8\0", 5)).has_value());
}

// A page may send a label of any length; one longer than every label fails without reading past the buffer.
TEST(aLabelLongerThanAnyFails) {
    CHECK(!get(std::string(encoding::longestLabel + 1, 'a')).has_value());
    CHECK(!get(std::string(100000, 'u')).has_value());
    CHECK(get("csisolatinhebrew") == Encoding::iso8859_8);
}

TEST(namesAreTheSpecsSpelling) {
    CHECK_EQUAL(encoding::encodingName(Encoding::utf8), std::string_view("UTF-8"));
    CHECK_EQUAL(encoding::encodingName(Encoding::windows1252), std::string_view("windows-1252"));
    CHECK_EQUAL(encoding::encodingName(Encoding::shiftJis), std::string_view("Shift_JIS"));
    CHECK_EQUAL(encoding::encodingName(Encoding::iso8859_8I), std::string_view("ISO-8859-8-I"));
    CHECK_EQUAL(encoding::encodingName(Encoding::xUserDefined), std::string_view("x-user-defined"));
}
