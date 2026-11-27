#pragma once

#include "base/byte_view.h"
#include "text/font.h"
#include "text/font_error.h"
#include "text/pair_lookup.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <vector>

namespace text {

struct KernTable;

// One format 0 subtable of the kern table (https://learn.microsoft.com/en-us/typography/opentype/spec/kern,
// https://developer.apple.com/fonts/TrueType-Reference-Manual/RM06/Chap6kern.html): pairs {left, right, value}
// sorted by left then right, checked strictly increasing when read, so a pair is one binary search. Views the font
// file's bytes, which must outlive it.
class KernSubtable {
public:
    // The pair's value in font units; nothing when the subtable does not list it.
    std::optional<std::int16_t> value(std::uint16_t left, std::uint16_t right) const;

    // The pair's value as HarfBuzz applies it (hb_kern_machine_t): value >> 1 onto the first glyph's advance, the
    // rest onto the second's advance and x placement, so the glyphs land where the whole value on the first would
    // put them, the boundary between them halfway.
    std::optional<PairAdjustment> adjustment(std::uint16_t left, std::uint16_t right) const;

    std::uint16_t pairCount() const {
        return pairTotal;
    }

private:
    friend std::expected<KernTable, FontError> readKernTable(const Font& font);
    KernSubtable(base::ByteView pairs, std::uint16_t pairTotal);

    base::ByteView pairs;
    std::uint16_t pairTotal = 0;
};

// The kern table's subtables that kern horizontal text, and what its other subtables change about marks.
struct KernTable {
    std::vector<KernSubtable> subtables;
    // A format 1 subtable, Apple's state machine, which we do not run: HarfBuzz then leaves marks' advances alone
    // (hb_ot_layout_has_machine_kerning).
    bool hasStateMachine = false;
    // A cross-stream subtable, which we do not run: HarfBuzz then leaves zeroed marks' offsets alone
    // (hb_ot_layout_has_cross_kerning).
    bool hasCrossStream = false;
};

// The kern table's subtables that kern horizontal text, in the file's order, each applied in turn, values adding.
// Microsoft's header (version 0) and Apple's (1.0) both read. Format 0 only; vertical, cross-stream and Apple's
// variation subtables are left out, as HarfBuzz leaves them (docs/research/KERNING.md). A subtable broken is dropped
// alone; when its header is cut short, or its length cannot reach the next, the ones after it are lost too. The
// last subtable's length is not read: fonts past 64 KB overflow it. MissingTable without kern; BadKern for a header
// cut short or of another version.
std::expected<KernTable, FontError> readKernTable(const Font& font);

} // namespace text
