#include "text/font.h"

namespace text {

namespace {

std::expected<base::ByteView, FontError> requiredTable(const TableDirectory& directory, std::string_view tag) {
    const auto table = directory.find(tagOf(tag));
    if (!table) {
        return std::unexpected(FontError::MissingTable);
    }
    return *table;
}

} // namespace

std::expected<Font, FontError> openFont(base::ByteView file, std::uint32_t index) {
    auto directory = readTableDirectory(file, index);
    if (!directory) {
        return std::unexpected(directory.error());
    }
    // maxp before hhea: hhea's numberOfHMetrics is checked against numGlyphs.
    const auto head = requiredTable(*directory, "head").and_then(readHead);
    if (!head) {
        return std::unexpected(head.error());
    }
    const auto maxp = requiredTable(*directory, "maxp").and_then(readMaxp);
    if (!maxp) {
        return std::unexpected(maxp.error());
    }
    const auto hhea = requiredTable(*directory, "hhea").and_then([&](base::ByteView table) {
        return readHhea(table, maxp->numGlyphs);
    });
    if (!hhea) {
        return std::unexpected(hhea.error());
    }
    const auto os2Table = directory->find(tagOf("OS/2"));
    return Font{
        .directory = std::move(*directory),
        .head = *head,
        .hhea = *hhea,
        .maxp = *maxp,
        .os2 = os2Table ? readOs2(*os2Table) : std::nullopt,
    };
}

} // namespace text
