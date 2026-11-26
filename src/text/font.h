#pragma once

#include "base/byte_view.h"
#include "text/font_error.h"
#include "text/header_tables.h"
#include "text/table_directory.h"

#include <cstdint>
#include <expected>
#include <optional>

namespace text {

// One font of a font file, opened: its table directory and the small tables every later read needs, all checked.
// Views the file's bytes, which must outlive it; other tables are read when first asked for
// (docs/architecture/text.md).
struct Font {
    TableDirectory directory;
    Head head;
    Hhea hhea;
    Maxp maxp;
    std::optional<Os2> os2;
};

// Font index of the file (0 unless a collection): the directory, then head, maxp, hhea and OS/2 if present. Never
// throws on a broken file: it is refused with the first problem found.
std::expected<Font, FontError> openFont(base::ByteView file, std::uint32_t index = 0);

} // namespace text
