#pragma once

#include <string_view>

namespace text {

// Why a font file was refused. Fonts come from pages, so a broken one is an answer, never an exception (rule 9).
enum class FontError {
    // The file ends before a structure it promises.
    TooShort,
    // The first four bytes name no font format we read.
    UnknownFormat,
    // A collection holding no fonts, or more than OTS's limit.
    BadCollection,
    // A font asked for past the number the file holds.
    FontIndexOutOfRange,
    // No tables, or more than OTS's limit.
    BadTableCount,
    // Records not sorted by tag, or one tag twice.
    BadDirectory,
    // A table's offset and length reach past the end of the file.
    TableOutsideFile,
    // A table every font needs is not there.
    MissingTable,
    BadHead,
    BadMaxp,
    BadHhea,
    // The cmap or the subtable read breaks a rule of its structure.
    BadCmap,
    // No cmap subtable of a format we read (4, 12), or none of the encoding asked for.
    NoUsableCmap,
    // loca holds fewer than numGlyphs + 1 offsets.
    BadLoca,
    // hmtx is shorter than numberOfHMetrics and numGlyphs ask.
    BadHmtx,
    // One glyph's bytes break a rule of glyf: that glyph alone is refused.
    BadGlyph,
    // One glyph needs more components or points than our limits allow.
    GlyphTooComplex,
    // A Coverage table of GPOS or GDEF breaks a rule of its format: the lookup reading it is dropped.
    BadCoverage,
    // A ClassDef table breaks a rule of its format.
    BadClassDef,
    // GDEF's header is cut short or of a major version we do not read.
    BadGdef,
    // GPOS or GSUB's header, script, feature or lookup list breaks a rule: the table is not used.
    BadLayoutTable,
    // One lookup's header or subtable offsets break a rule: that lookup alone is dropped.
    BadLookup,
    // The kern table's header is cut short or of a version we do not read.
    BadKern,
};

// The error's name as written above, for messages and tests.
std::string_view nameOf(FontError error);

} // namespace text
