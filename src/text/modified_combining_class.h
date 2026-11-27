#pragma once

#include <cstdint>

namespace text {

// A mark's combining class as HarfBuzz compares them when it reorders marks and decides whether CGJ blocks a
// ligature (_hb_glyph_info_get_modified_combining_class): Canonical_Combining_Class, a few classes renumbered so marks
// sort as their scripts' fonts expect, and three marks moved; 0 for a character that is not a mark (General_Category
// Mn, Mc or Me), as HarfBuzz keeps it for marks alone (_hb_glyph_info_set_unicode_props).
std::uint8_t modifiedCombiningClass(char32_t codePoint);

} // namespace text
