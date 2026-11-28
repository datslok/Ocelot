#include "test.h"

#include "encoding/bom_sniff.h"

#include <cstdint>
#include <string_view>
#include <vector>

// The BOM sniff (https://encoding.spec.whatwg.org/#bom-sniff): a byte order mark names its encoding and its length.

namespace {

using encoding::Encoding;

encoding::BomSniffResult sniff(std::string_view text) {
    const std::vector<std::uint8_t> bytes(text.begin(), text.end());
    return encoding::bomSniff(bytes);
}

} // namespace

TEST(eachByteOrderMarkNamesItsEncoding) {
    const encoding::BomSniffResult utf8 = sniff("\xEF\xBB\xBF<html>");
    CHECK(utf8.encoding == Encoding::utf8);
    CHECK_EQUAL(utf8.length, std::size_t{3});
    const encoding::BomSniffResult bigEndian = sniff(std::string_view("\xFE\xFF\x00<", 4));
    CHECK(bigEndian.encoding == Encoding::utf16be);
    CHECK_EQUAL(bigEndian.length, std::size_t{2});
    const encoding::BomSniffResult littleEndian = sniff(std::string_view("\xFF\xFE<\x00", 4));
    CHECK(littleEndian.encoding == Encoding::utf16le);
    CHECK_EQUAL(littleEndian.length, std::size_t{2});
}

// A UTF-16 mark needs only its two bytes; UTF-8's needs all three.
TEST(aStreamOfJustTheMarkIsSniffed) {
    CHECK(sniff("\xFE\xFF").encoding == Encoding::utf16be);
    CHECK(sniff("\xFF\xFE").encoding == Encoding::utf16le);
    CHECK(sniff("\xEF\xBB\xBF").encoding == Encoding::utf8);
    CHECK(!sniff("\xEF\xBB").encoding.has_value());
}

TEST(noMarkIsNothing) {
    for (std::string_view text : {"", "<", "<!DOCTYPE html>", "\xEF\xBF\xBD", "\xFE", "\xFF\xFF", "\xBB\xBF"}) {
        const encoding::BomSniffResult result = sniff(text);
        CHECK(!result.encoding.has_value());
        CHECK_EQUAL(result.length, std::size_t{0});
    }
}

// UTF-32's little-endian mark starts with UTF-16LE's: the spec has no UTF-32, so it reads as UTF-16LE.
TEST(utf32LittleEndianReadsAsUtf16) {
    CHECK(sniff(std::string_view("\xFF\xFE\x00\x00", 4)).encoding == Encoding::utf16le);
}
