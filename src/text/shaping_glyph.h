#pragma once

#include "text/glyph_definitions.h"
#include "text/glyph_digest.h"

#include <cstdint>
#include <span>

namespace text {

// A glyph as shaping carries it from the cmap through substitution and kerning, as HarfBuzz's hb_glyph_info_t: its
// cluster, the UTF-16 index of where its grapheme cluster starts; the character it came from; and the properties
// lookups skip it by, GDEF's or its character's (GlyphDefinitions::hasGlyphClasses).
struct ShapingGlyph {
    std::uint16_t glyph = 0;
    std::uint32_t cluster = 0;
    char32_t codePoint = 0;
    // A default-ignorable character no substitution has touched (_hb_glyph_info_is_default_ignorable): no pair takes
    // it as its second glyph, as HarfBuzz's matcher skips it (may_skip in hb-ot-layout-gsubgpos.hh), so A, U+200B, V
    // kerns as AV; and it is hidden after kerning.
    bool defaultIgnorable = false;
    // A default-ignorable GSUB's matching never passes over (UPROPS_MASK_HIDDEN, _hb_glyph_info_is_hidden): Mongolian
    // free variation selectors, tags, and CGJ where it keeps marks apart (Shaper's unhideGraphemeJoiners).
    bool hidden = false;
    // A space the font lacks, drawn as its U+0020 and sized by its kind once substitution is done, unless it was
    // ligated (_hb_ot_shape_fallback_spaces).
    bool fallbackSpace = false;
    // Made by a ligature substitution, and by a multiple one since (HB_OT_LAYOUT_GLYPH_PROPS_LIGATED, MULTIPLIED).
    bool ligated = false;
    bool multiplied = false;
    // HarfBuzz's lig_props byte, read and written by the functions below: a ligature id in the top three bits; for a
    // ligature, ligatureBase and its component count; for a mark inside one, the component it follows.
    std::uint8_t ligatureProperties = 0;
    GlyphProperties properties = {};
};

// IS_LIG_BASE in hb-ot-layout.hh.
inline constexpr std::uint8_t ligatureBase = 0x10;

inline std::uint8_t ligatureId(const ShapingGlyph& glyph) {
    return glyph.ligatureProperties >> 5;
}

// The component of its ligature the glyph follows, 0 for none or for the ligature itself (_hb_glyph_info_get_lig_comp).
inline std::uint8_t ligatureComponent(const ShapingGlyph& glyph) {
    return (glyph.ligatureProperties & ligatureBase) != 0 ? 0 : glyph.ligatureProperties & 0x0F;
}

// How many components a ligature stands for, 1 for any other glyph (_hb_glyph_info_get_lig_num_comps).
inline std::uint8_t componentCount(const ShapingGlyph& glyph) {
    const bool ligature = glyph.properties.glyphClass == GlyphClass::Ligature;
    return ligature && (glyph.ligatureProperties & ligatureBase) != 0 ? glyph.ligatureProperties & 0x0F : 1;
}

// As componentCount, but 0 for the later pieces of a glyph a multiple substitution split, which belong to the first
// piece's component (_hb_glyph_info_get_lig_num_comps_in_ligation, harfbuzz issue 4969).
inline std::uint8_t componentsInLigation(const ShapingGlyph& glyph) {
    return glyph.multiplied && ligatureComponent(glyph) != 0 ? 0 : componentCount(glyph);
}

// A ligature's id and component count, the count kept to four bits as HarfBuzz keeps it
// (_hb_glyph_info_set_lig_props_for_ligature).
inline void setLigature(ShapingGlyph& glyph, std::uint8_t id, unsigned componentTotal) {
    glyph.ligatureProperties = static_cast<std::uint8_t>((id << 5) | ligatureBase | (componentTotal & 0x0F));
}

// A glyph inside a ligature: its id and the component it follows, four bits (_hb_glyph_info_set_lig_props_for_mark).
inline void setLigatureComponent(ShapingGlyph& glyph, std::uint8_t id, unsigned component) {
    glyph.ligatureProperties = static_cast<std::uint8_t>((id << 5) | (component & 0x0F));
}

// How a substitution made a glyph, for _set_glyph_class: in place, as a ligature or as one piece of a multiple one.
enum class Made {
    Replaced,
    Ligated,
    Multiplied,
};

// The glyph a substitution makes, as HarfBuzz's replace_glyph, replace_glyph_with_ligature and
// output_glyph_for_component: the old one's cluster, character, kind of fallback space and ligature properties, as
// HarfBuzz copies its info; substituted, so no longer a default-ignorable to hide; ligated or multiplied as it was
// made; its properties GDEF's when GDEF has glyph classes, else the class guessed (Unlisted for no guess, its
// attachment class gone), else the old one's (_set_glyph_class).
inline ShapingGlyph substituted(const ShapingGlyph& old, std::uint16_t glyph, const GlyphDefinitions& definitions,
                                Made made = Made::Replaced, GlyphClass classGuess = GlyphClass::Unlisted) {
    ShapingGlyph result = old;
    result.glyph = glyph;
    result.defaultIgnorable = false;
    if (made == Made::Ligated) {
        result.ligated = true;
        result.multiplied = false;
    }
    if (made == Made::Multiplied) {
        result.multiplied = true;
    }
    if (definitions.hasGlyphClasses) {
        result.properties = definitions.propertiesOf(glyph);
    } else if (classGuess != GlyphClass::Unlisted) {
        result.properties = {.glyphClass = classGuess};
    }
    return result;
}

// The digest of the run's glyphs, which lookups that cannot apply in it are skipped by.
inline GlyphDigest digestOf(std::span<const ShapingGlyph> glyphs) {
    GlyphDigest digest;
    for (const ShapingGlyph& glyph : glyphs) {
        digest.add(glyph.glyph);
    }
    return digest;
}

} // namespace text
