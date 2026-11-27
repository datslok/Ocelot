#include "text/shaper.h"

#include "base/utf16.h"
#include "text/cluster_merge.h"
#include "text/grapheme_clusters.h"
#include "text/modified_combining_class.h"
#include "unicode/default_ignorable_code_point.h"

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>

namespace text {

namespace {

constexpr char32_t replacementCharacter = 0xFFFD;
constexpr char32_t space = 0x0020;
constexpr char32_t hyphen = 0x2010;
constexpr char32_t nonBreakingHyphen = 0x2011;

// U+2000 EN QUAD and U+2001 EM QUAD decompose canonically to U+2002 EN SPACE and U+2003 EM SPACE (UnicodeData.txt),
// which HarfBuzz tries before the space fallback (decompose in hb-ot-shape-normalize.cc); 0 for any other character.
char32_t canonicalSpace(char32_t codePoint) {
    switch (codePoint) {
    case 0x2000:
        return 0x2002;
    case 0x2001:
        return 0x2003;
    default:
        return 0;
    }
}

// The spaces HarfBuzz draws as the font's U+0020 when the font lacks them (hb_unicode_funcs_t::space_fallback_type,
// "all GC=Zs chars that can use a fallback"): U+1680 OGHAM SPACE MARK is the one Zs left out.
bool hasSpaceFallback(char32_t codePoint) {
    switch (codePoint) {
    case 0x00A0:
    case 0x202F:
    case 0x205F:
    case 0x3000:
        return true;
    default:
        return codePoint >= 0x2000 && codePoint <= 0x200A;
    }
}

// The em divided by this for the spaces sized as a fraction of it, else 0.
std::int32_t emDivisorOf(char32_t space) {
    switch (space) {
    case 0x2001: // EM QUAD
    case 0x2003: // EM SPACE
    case 0x3000: // IDEOGRAPHIC SPACE
        return 1;
    case 0x2000: // EN QUAD
    case 0x2002: // EN SPACE
        return 2;
    case 0x2004: // THREE-PER-EM SPACE
        return 3;
    case 0x2005: // FOUR-PER-EM SPACE
        return 4;
    case 0x2009: // THIN SPACE
        return 5;
    case 0x2006: // SIX-PER-EM SPACE
        return 6;
    case 0x200A: // HAIR SPACE
        return 16;
    default:
        return 0;
    }
}

// Default_Ignorable_Code_Point but the four Hangul fillers, which "Uniscribe has implemented ... with regular spacing
// glyphs, and that's the way fonts are made to work", and U+1BCA0..U+1BCA3 (harfbuzz issue 503): HarfBuzz draws those
// (hb_unicode_funcs_t::is_default_ignorable).
bool isHiddenWhenShaped(char32_t codePoint) {
    const bool hangulFiller = codePoint == 0x115F || codePoint == 0x1160 || codePoint == 0x3164 || codePoint == 0xFFA0;
    const bool shorthandFormat = codePoint >= 0x1BCA0 && codePoint <= 0x1BCA3;
    return !hangulFiller && !shorthandFormat && unicode::isDefaultIgnorableCodePoint(codePoint);
}

constexpr char32_t graphemeJoiner = 0x034F;

// The characters HarfBuzz marks hidden (_hb_glyph_info_set_unicode_props): MONGOLIAN FREE VARIATION SELECTOR ONE to
// FOUR, "need to be non-ignorable during shaping" (harfbuzz issue 234); the tags (issue 463); COMBINING GRAPHEME
// JOINER, which "should not be skipped during GSUB either" (issue 554).
bool isHiddenInSubstitution(char32_t codePoint) {
    const bool variationSelector = (codePoint >= 0x180B && codePoint <= 0x180D) || codePoint == 0x180F;
    const bool tag = codePoint >= 0xE0020 && codePoint <= 0xE007F;
    return variationSelector || tag || codePoint == graphemeJoiner;
}

// A CGJ that keeps no marks from reordering is passed over after all (_hb_ot_shape_normalize, harfbuzz issue 554):
// one between the run's first and last characters whose next character's class is 0, or not below the one before.
void unhideGraphemeJoiners(std::span<ShapingGlyph> glyphs) {
    for (std::size_t index = 1; index + 1 < glyphs.size(); ++index) {
        if (glyphs[index].codePoint != graphemeJoiner) {
            continue;
        }
        const std::uint8_t before = modifiedCombiningClass(glyphs[index - 1].codePoint);
        const std::uint8_t after = modifiedCombiningClass(glyphs[index + 1].codePoint);
        if (after == 0 || before <= after) {
            glyphs[index].hidden = false;
        }
    }
}

} // namespace

std::expected<Shaper, FontError> Shaper::read(const Font& font, std::uint32_t scriptTag, std::uint32_t languageTag,
                                              std::span<const PlannedFeature> substitutions) {
    auto map = readCharacterMap(font);
    if (!map) {
        return std::unexpected(map.error());
    }
    auto glyphs = GlyphData::read(font);
    if (!glyphs) {
        return std::unexpected(glyphs.error());
    }
    return Shaper(std::move(*map), std::move(*glyphs), Substitution::read(font, scriptTag, languageTag, substitutions),
                  Kerning::read(font, scriptTag, languageTag), font.head.unitsPerEm);
}

Shaper::Shaper(CharacterMap map, GlyphData glyphs, Substitution substitution, Kerning kerning, std::uint16_t unitsPerEm)
    : map(std::move(map)), glyphs(std::move(glyphs)), substitution(std::move(substitution)),
      kerning(std::move(kerning)), unitsPerEm(unitsPerEm), spaceGlyph(this->map.glyphFor(space)) {}

void Shaper::shape(std::span<const char16_t> run, std::vector<ShapedGlyph>& out) {
    // Clusters are 32 bits, as HarfBuzz's: a run is a piece of one text node, far shorter.
    if (run.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error("a run of more than 2^32 code units");
    }
    runGlyphs.clear();
    // Each character's cluster is where its grapheme cluster starts (grapheme_clusters.h).
    std::uint32_t cluster = 0;
    char32_t previous = 0;
    bool previousContinues = false;
    for (std::size_t position = 0; position < run.size();) {
        const base::CodePointRead read = base::codePointAt(run, position);
        const char32_t codePoint = base::isSurrogate(read.codePoint) ? replacementCharacter : read.codePoint;
        const bool continues = position != 0 && continuesCluster(codePoint, previous, previousContinues);
        if (!continues) {
            cluster = static_cast<std::uint32_t>(position);
        }
        runGlyphs.push_back(glyphFor(codePoint, cluster));
        previous = codePoint;
        previousContinues = continues;
        position += read.length;
    }

    unhideGraphemeJoiners(runGlyphs);
    substitution.apply(runGlyphs, spareGlyphs, kerning.glyphDefinitions());
    position(out);
    adjustments.assign(runGlyphs.size(), ValueRecord{});
    kerning.apply(runGlyphs, adjustments);
    // Horizontal text: yAdvance moves the pen down, which nothing horizontal does (HarfBuzz drops it too).
    for (std::size_t index = 0; index < out.size(); ++index) {
        out[index].xAdvance += adjustments[index].xAdvance;
        out[index].xOffset += adjustments[index].xPlacement;
        out[index].yOffset += adjustments[index].yPlacement;
    }
    zeroMarks(out);
    hideDefaultIgnorables(out);
}

// GDEF's classes when it has them, else the character's, as HarfBuzz (hb_ot_substitute_plan).
GlyphProperties Shaper::propertiesOf(std::uint16_t glyph, char32_t codePoint, bool defaultIgnorable) const {
    const GlyphDefinitions& definitions = kerning.glyphDefinitions();
    if (definitions.hasGlyphClasses) {
        return definitions.propertiesOf(glyph);
    }
    return synthesizedProperties(codePoint, defaultIgnorable);
}

// After kerning, as the default shaper's HB_OT_SHAPE_ZERO_WIDTH_MARKS_BY_GDEF_LATE (zero_mark_widths_by_gdef in
// hb-ot-shape.cc): each mark keeps no advance, its offset first moved back by the advance it had when nothing will
// place it. Its y advance HarfBuzz zeroes too is always 0 here.
void Shaper::zeroMarks(std::vector<ShapedGlyph>& out) const {
    if (!kerning.zeroesMarks()) {
        return;
    }
    for (std::size_t index = 0; index < out.size(); ++index) {
        if (runGlyphs[index].properties.glyphClass != GlyphClass::Mark) {
            continue;
        }
        if (kerning.shiftsZeroedMarks()) {
            out[index].xOffset -= out[index].xAdvance;
        }
        out[index].xAdvance = 0;
    }
}

// The character's glyph: cmap's, else HarfBuzz's fallbacks for a character the font lacks in their order
// (decompose_current_character in hb-ot-shape-normalize.cc): the canonical decomposition of U+2000 and U+2001, a space
// as the font's U+0020, U+2011 as U+2010. Else .notdef.
ShapingGlyph Shaper::glyphFor(char32_t codePoint, std::uint32_t cluster) const {
    const bool ignorable = isHiddenWhenShaped(codePoint);
    std::uint16_t glyph = map.glyphFor(codePoint);
    if (glyph == 0 && canonicalSpace(codePoint) != 0) {
        glyph = map.glyphFor(canonicalSpace(codePoint));
    }
    const bool fallbackSpace = glyph == 0 && spaceGlyph != 0 && hasSpaceFallback(codePoint);
    if (fallbackSpace) {
        glyph = spaceGlyph;
    }
    if (glyph == 0 && codePoint == nonBreakingHyphen) {
        glyph = map.glyphFor(hyphen);
    }
    return {
        .glyph = glyph,
        .cluster = cluster,
        .codePoint = codePoint,
        .defaultIgnorable = ignorable,
        .hidden = isHiddenInSubstitution(codePoint),
        .fallbackSpace = fallbackSpace,
        .properties = propertiesOf(glyph, codePoint, ignorable),
    };
}

// Each glyph into out, its advance from hmtx, or a fallback space's by its kind, read once substitution has chosen
// the glyphs, as HarfBuzz (hb_ot_position_default, then _hb_ot_shape_fallback_spaces).
void Shaper::position(std::vector<ShapedGlyph>& out) const {
    out.clear();
    for (const ShapingGlyph& glyph : runGlyphs) {
        out.push_back({
            .glyph = glyph.glyph,
            .cluster = glyph.cluster,
            .xAdvance =
                glyph.fallbackSpace && !glyph.ligated ? fallbackSpaceAdvance(glyph.codePoint) : advanceOf(glyph.glyph),
        });
    }
}

std::int32_t Shaper::advanceOf(std::uint16_t glyph) const {
    return glyphs.metrics(glyph).advanceWidth;
}

// HarfBuzz's width for a space drawn as U+0020 (_hb_ot_shape_fallback_spaces in hb-ot-shape-fallback.cc), in font
// units: a fraction of the em rounded, 4/18 em truncated, a digit's or a full stop's width, or half the space's.
std::int32_t Shaper::fallbackSpaceAdvance(char32_t fallbackSpace) const {
    const std::int32_t spaceAdvance = advanceOf(spaceGlyph);
    if (const std::int32_t divisor = emDivisorOf(fallbackSpace); divisor != 0) {
        return (unitsPerEm + divisor / 2) / divisor;
    }
    switch (fallbackSpace) {
    case 0x205F: // MEDIUM MATHEMATICAL SPACE
        return unitsPerEm * 4 / 18;
    case 0x2007: // FIGURE SPACE
        return firstAdvanceOf({U'0', U'1', U'2', U'3', U'4', U'5', U'6', U'7', U'8', U'9'}, spaceAdvance);
    case 0x2008: // PUNCTUATION SPACE
        return firstAdvanceOf({U'.', U','}, spaceAdvance);
    case 0x202F: // NARROW NO-BREAK SPACE: "a percentage of the space width makes more sense. Half is as good as any."
        return spaceAdvance / 2;
    default: // NO-BREAK SPACE, as U+0020
        return spaceAdvance;
    }
}

// The advance of the first of the characters the font has, else the fallback.
std::int32_t Shaper::firstAdvanceOf(std::initializer_list<char32_t> characters, std::int32_t fallback) const {
    for (char32_t character : characters) {
        if (const std::uint16_t glyph = map.glyphFor(character); glyph != 0) {
            return advanceOf(glyph);
        }
    }
    return fallback;
}

// After kerning, as HarfBuzz (hb_ot_zero_width_default_ignorables, then hb_ot_hide_default_ignorables in
// hb-ot-shape.cc): a default-ignorable keeps no advance or x offset and is drawn as the font's space, or is left out
// when the font has none. The y offset stays, as HarfBuzz zeroes only the offset along the line.
void Shaper::hideDefaultIgnorables(std::vector<ShapedGlyph>& out) const {
    std::size_t kept = 0;
    ClusterCarry carry;
    for (std::size_t index = 0; index < out.size(); ++index) {
        ShapedGlyph glyph = out[index];
        glyph.cluster = carry.clusterOf(glyph);
        if (runGlyphs[index].defaultIgnorable) {
            if (spaceGlyph == 0) {
                if (kept == 0) {
                    carry.leaveOut(std::span<const ShapedGlyph>(out), index);
                }
                continue;
            }
            glyph.glyph = spaceGlyph;
            glyph.xAdvance = 0;
            glyph.xOffset = 0;
        }
        out[kept++] = glyph;
    }
    out.resize(kept);
}

} // namespace text
