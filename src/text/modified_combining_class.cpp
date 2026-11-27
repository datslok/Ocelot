#include "text/modified_combining_class.h"

#include "unicode/canonical_combining_class.h"

#include <array>
#include <cstddef>

namespace text {

namespace {

struct Renumbered {
    std::uint8_t canonical = 0;
    std::uint8_t modified = 0;
};

// HarfBuzz 15.2.0's _hb_modified_combining_class (hb-unicode.cc) where it is not the class itself, its numbers from
// the HB_MODIFIED_COMBINING_CLASS_CCC macros in hb-unicode.hh: Hebrew points in the order fonts expect (sheva,
// hataf segol ... point varika), Arabic's shadda before the other harakat, Telugu's length marks, Thai's and
// Tibetan's vowel signs.
constexpr std::array<Renumbered, 28> renumbered = {{
    {.canonical = 10, .modified = 22},   {.canonical = 11, .modified = 15}, {.canonical = 12, .modified = 16},
    {.canonical = 13, .modified = 17},   {.canonical = 14, .modified = 23}, {.canonical = 15, .modified = 18},
    {.canonical = 16, .modified = 19},   {.canonical = 17, .modified = 20}, {.canonical = 18, .modified = 21},
    {.canonical = 19, .modified = 14},   {.canonical = 20, .modified = 24}, {.canonical = 21, .modified = 12},
    {.canonical = 22, .modified = 25},   {.canonical = 23, .modified = 13}, {.canonical = 24, .modified = 10},
    {.canonical = 25, .modified = 11},   {.canonical = 27, .modified = 28}, {.canonical = 28, .modified = 29},
    {.canonical = 29, .modified = 30},   {.canonical = 30, .modified = 31}, {.canonical = 31, .modified = 32},
    {.canonical = 32, .modified = 33},   {.canonical = 33, .modified = 27}, {.canonical = 84, .modified = 4},
    {.canonical = 91, .modified = 5},    {.canonical = 103, .modified = 3}, {.canonical = 130, .modified = 132},
    {.canonical = 132, .modified = 131},
}};

constexpr std::array<std::uint8_t, 256> modifiedClasses = [] {
    std::array<std::uint8_t, 256> classes{};
    for (std::size_t canonical = 0; canonical < classes.size(); ++canonical) {
        classes[canonical] = static_cast<std::uint8_t>(canonical);
    }
    for (const Renumbered& change : renumbered) {
        classes[change.canonical] = change.modified;
    }
    return classes;
}();

} // namespace

// The three marks hb_unicode_funcs_t::modified_combining_class moves: TAI THAM CONSONANT SIGN SAKOT after any tone
// mark, TIBETAN SYMBOL PADMA GDAN after any vowel sign, TIBETAN MARK TSA -PHRU before U+0F74. HarfBuzz asks first
// whether the character is a mark; every character of a class but 0 is one (a test checks it), so ours need not.
std::uint8_t modifiedCombiningClass(char32_t codePoint) {
    switch (codePoint) {
    case 0x1A60:
    case 0x0FC6:
        return 254;
    case 0x0F39:
        return 127;
    default:
        return modifiedClasses[unicode::canonicalCombiningClass(codePoint)];
    }
}

} // namespace text
