#include "text/table_directory.h"

#include <algorithm>

namespace text {

namespace {

constexpr std::uint64_t directoryHeaderSize = 12;
constexpr std::uint64_t tableRecordSize = 16;
constexpr std::uint64_t collectionHeaderSize = 12;

// OTS's limits (ots.h): at most 4095 tables a font and 65536 fonts a collection. Fonts on Windows have at most 26
// tables (docs/research/FONTS.md).
constexpr std::uint16_t maxTables = 4095;
constexpr std::uint32_t maxFonts = 0x10000;

constexpr std::uint32_t collectionTag = tagOf("ttcf");

// TrueType outlines (0x00010000, and Apple's "true", which the spec says OpenType fonts should not use but which
// old Mac fonts do), CFF outlines ("OTTO").
bool isFontVersion(std::uint32_t version) {
    return version == 0x00010000 || version == tagOf("true") || version == tagOf("OTTO");
}

// The collection's font count, its header and offsets checked to fit (otff#ttc-header). Versions 1.0 and 2.0 differ
// only in the DSIG fields after the offsets, which we do not read, so the version is not checked.
std::expected<std::uint32_t, FontError> collectionFontCount(base::ByteView file) {
    const auto header = file.slice(0, collectionHeaderSize);
    if (!header) {
        return std::unexpected(FontError::TooShort);
    }
    const std::uint32_t numFonts = header->u32(8);
    if (numFonts == 0 || numFonts > maxFonts) {
        return std::unexpected(FontError::BadCollection);
    }
    if (!file.slice(collectionHeaderSize, std::uint64_t{4} * numFonts)) {
        return std::unexpected(FontError::TooShort);
    }
    return numFonts;
}

bool isCollection(base::ByteView file) {
    return file.size() >= 4 && file.u32(0) == collectionTag;
}

// Where font index's directory starts: 0 in a font file, the collection's offset for it otherwise.
std::expected<std::uint64_t, FontError> directoryOffset(base::ByteView file, std::uint32_t index) {
    const auto count = fontCount(file);
    if (!count) {
        return std::unexpected(count.error());
    }
    if (index >= *count) {
        return std::unexpected(FontError::FontIndexOutOfRange);
    }
    if (!isCollection(file)) {
        return 0;
    }
    return file.u32(collectionHeaderSize + std::uint64_t{4} * index);
}

} // namespace

std::string tagName(std::uint32_t tag) {
    std::string name(4, ' ');
    for (int index = 0; index < 4; ++index) {
        name[index] = static_cast<char>(tag >> (24 - 8 * index));
    }
    return name;
}

std::optional<base::ByteView> TableDirectory::find(std::uint32_t tag) const {
    const auto found = std::ranges::lower_bound(records, tag, {}, &TableRecord::tag);
    if (found == records.end() || found->tag != tag) {
        return std::nullopt;
    }
    // Checked when the directory was read.
    return file.slice(found->offset, found->length);
}

std::expected<std::uint32_t, FontError> fontCount(base::ByteView file) {
    if (file.size() < 4) {
        return std::unexpected(FontError::TooShort);
    }
    if (isCollection(file)) {
        return collectionFontCount(file);
    }
    if (!isFontVersion(file.u32(0))) {
        return std::unexpected(FontError::UnknownFormat);
    }
    return 1;
}

std::expected<TableDirectory, FontError> readTableDirectory(base::ByteView file, std::uint32_t index) {
    const auto offset = directoryOffset(file, index);
    if (!offset) {
        return std::unexpected(offset.error());
    }
    const auto header = file.slice(*offset, directoryHeaderSize);
    if (!header) {
        return std::unexpected(FontError::TooShort);
    }
    TableDirectory directory{.file = file, .sfntVersion = header->u32(0), .records = {}};
    // A collection's offset pointing at another collection header lands here too.
    if (!isFontVersion(directory.sfntVersion)) {
        return std::unexpected(FontError::UnknownFormat);
    }
    const std::uint16_t numTables = header->u16(4);
    if (numTables == 0 || numTables > maxTables) {
        return std::unexpected(FontError::BadTableCount);
    }
    // searchRange, entrySelector and rangeShift (bytes 6 to 11) are not read: the spec says to compute them, as wrong
    // values are "a potential attack vector"; find() searches the records itself.
    const auto records = file.slice(*offset + directoryHeaderSize, tableRecordSize * numTables);
    if (!records) {
        return std::unexpected(FontError::TooShort);
    }
    directory.records.reserve(numTables);
    for (std::size_t recordIndex = 0; recordIndex < numTables; ++recordIndex) {
        const std::size_t at = recordIndex * tableRecordSize;
        const TableRecord record{
            .tag = records->u32(at),
            .checksum = records->u32(at + 4),
            .offset = records->u32(at + 8),
            .length = records->u32(at + 12),
        };
        // "Table records in the table directory must be sorted in ascending order by tag"; two of one tag give
        // "unpredictable" results. All 166 faces on Windows and both test fonts are sorted (docs/research/FONTS.md).
        if (!directory.records.empty() && record.tag <= directory.records.back().tag) {
            return std::unexpected(FontError::BadDirectory);
        }
        if (!file.slice(record.offset, record.length)) {
            return std::unexpected(FontError::TableOutsideFile);
        }
        // The checksum is kept, not checked: a wrong one says nothing about whether the table reads correctly.
        directory.records.push_back(record);
    }
    return directory;
}

} // namespace text
