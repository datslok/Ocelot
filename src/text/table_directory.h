#pragma once

#include "base/byte_view.h"
#include "text/font_error.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace text {

// A table's four-character tag as the 32-bit number the file stores ("head" is 0x68656164). Throws unless four
// characters: a programmer's mistake, as tags come from our code, never from a file.
constexpr std::uint32_t tagOf(std::string_view name) {
    if (name.size() != 4) {
        throw std::invalid_argument("a tag is four characters");
    }
    std::uint32_t tag = 0;
    for (char character : name) {
        tag = tag << 8 | static_cast<std::uint8_t>(character);
    }
    return tag;
}

// The tag as its four characters, for messages and tests.
std::string tagName(std::uint32_t tag);

struct TableRecord {
    std::uint32_t tag = 0;
    std::uint32_t checksum = 0;
    // From the start of the file, also in a collection.
    std::uint32_t offset = 0;
    std::uint32_t length = 0;
};

// One font's table directory (https://learn.microsoft.com/en-us/typography/opentype/spec/otff#table-directory),
// every record checked to lie inside the file. Views the file's bytes, which must outlive it.
struct TableDirectory {
    base::ByteView file;
    // 0x00010000 or "true" for TrueType outlines, "OTTO" for CFF.
    std::uint32_t sfntVersion = 0;
    // Sorted by tag, no tag twice.
    std::vector<TableRecord> records;

    // The table's bytes; nothing when the font has no such table.
    std::optional<base::ByteView> find(std::uint32_t tag) const;
};

// How many fonts the file holds: 1 for a font file, numFonts for a collection ("ttcf").
std::expected<std::uint32_t, FontError> fontCount(base::ByteView file);

// The directory of font index in the file: 0 for a font file, 0 to fontCount - 1 in a collection.
std::expected<TableDirectory, FontError> readTableDirectory(base::ByteView file, std::uint32_t index);

} // namespace text
