#pragma once

#include "base/byte_view.h"
#include "text/font_error.h"
#include "text/glyph_digest.h"

#include <cstdint>
#include <expected>
#include <optional>

namespace text {

// A Coverage table of GPOS, GSUB or GDEF (https://learn.microsoft.com/en-us/typography/opentype/spec/chapter2
// #coverage-table): the glyphs a subtable applies to, each with its Coverage Index, its place among them. Format 1
// lists the glyphs, format 2 ranges of them; checked whole when read, so a lookup is a binary search that cannot go
// wrong. Views the font file's bytes, which must outlive it.
class Coverage {
public:
    // One covering no glyph.
    Coverage() = default;

    // The table starting at the subtable's offset to it; its length is read from it.
    static std::expected<Coverage, FontError> read(base::ByteView fromOffset);

    // The glyph's Coverage Index, or nothing when the table does not cover it.
    std::optional<std::uint32_t> indexOf(std::uint16_t glyph) const;

    // Every glyph it covers added to the digest, as HarfBuzz's collect_coverage: format 1's one by one, format 2's
    // a range at a time.
    void addTo(GlyphDigest& digest) const;

    // How many glyphs it covers: the Coverage Indices run from 0 to one less.
    std::uint32_t size() const {
        return coveredCount;
    }

private:
    Coverage(base::ByteView table, std::uint16_t format, std::uint16_t entryCount, std::uint32_t coveredCount);

    base::ByteView table;
    std::uint16_t format = 0;
    // Format 1's glyphs or format 2's ranges.
    std::uint16_t entryCount = 0;
    std::uint32_t coveredCount = 0;
};

} // namespace text
