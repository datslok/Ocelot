#pragma once

#include "text/class_def.h"
#include "text/coverage.h"
#include "text/font.h"
#include "text/font_error.h"

#include <cstdint>
#include <expected>
#include <vector>

namespace text {

// GDEF's glyph classes (https://learn.microsoft.com/en-us/typography/opentype/spec/gdef#glyph-class-definition-table),
// the ones lookup flags skip by.
enum class GlyphClass : std::uint16_t {
    Unlisted = 0,
    Base = 1,
    Ligature = 2,
    Mark = 3,
    Component = 4,
};

// The parts of GDEF (https://learn.microsoft.com/en-us/typography/opentype/spec/gdef) that say which glyphs a lookup
// skips. Each part is empty when GDEF or its offset is missing: a ClassDef listing no glyph, no mark glyph sets.
// Views the font file's bytes, which must outlive it.
struct GlyphDefinitions {
    ClassDef glyphClasses;
    // Each mark's mark attachment class, which a lookup flag's high byte can name.
    ClassDef markAttachClasses;
    // Version 1.2's mark glyph sets, which a lookup's markFilteringSet names by index.
    std::vector<Coverage> markGlyphSets;

    // Whether a lookup of this flag and mark filtering set skips the glyph (GPOS/GSUB #lookup-table): glyph
    // classes its flag ignores, and marks outside the set, or of another attachment class, that it names.
    bool skips(std::uint16_t glyph, std::uint16_t lookupFlag, std::uint16_t markFilteringSet) const;
};

// The font's GDEF, every part checked when read: empty without GDEF; BadGdef for a header cut short, of a major
// version but 1 or a MarkGlyphSets table broken; a broken class definition or set's Coverage gives its own error.
// Read when shaping first needs it, as the cmap is.
std::expected<GlyphDefinitions, FontError> readGlyphDefinitions(const Font& font);

} // namespace text
