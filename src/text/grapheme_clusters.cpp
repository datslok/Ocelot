#include "text/grapheme_clusters.h"

#include "unicode/extended_pictographic.h"
#include "unicode/general_category.h"

namespace text {

namespace {

constexpr char32_t zeroWidthJoiner = 0x200D;

bool isMark(unicode::GeneralCategory category) {
    using enum unicode::GeneralCategory;
    return category == Mn || category == Mc || category == Me;
}

// HarfBuzz skips these before its other checks: Lu, Ll, Lt, Lo and Zs, not Lm, which U+FF9E and U+FF9F are.
bool isLetterOrSpace(unicode::GeneralCategory category) {
    using enum unicode::GeneralCategory;
    return category == Lu || category == Ll || category == Lt || category == Lo || category == Zs;
}

bool isRegionalIndicator(char32_t codePoint) {
    return codePoint >= 0x1F1E6 && codePoint <= 0x1F1FF;
}

// U+FF9E..U+FF9F, the halfwidth Katakana sound marks (harfbuzz issue 3844), and the tags of emoji subregion flags
// (harfbuzz issue 1556): the Other_Grapheme_Extend characters that are not marks, but ZWNJ, kept apart on purpose.
bool isOtherGraphemeExtend(char32_t codePoint) {
    return (codePoint >= 0xFF9E && codePoint <= 0xFF9F) || (codePoint >= 0xE0020 && codePoint <= 0xE007F);
}

} // namespace

bool continuesCluster(char32_t codePoint, char32_t previous, bool previousContinues) {
    if (codePoint < 0x80) {
        return false;
    }
    if (previous == zeroWidthJoiner && unicode::isExtendedPictographic(codePoint)) {
        return true;
    }
    const unicode::GeneralCategory category = unicode::generalCategory(codePoint);
    if (isMark(category)) {
        return true;
    }
    if (isLetterOrSpace(category)) {
        return false;
    }
    const bool emojiModifier = category == unicode::GeneralCategory::Sk && codePoint >= 0x1F3FB && codePoint <= 0x1F3FF;
    const bool pairedFlag = isRegionalIndicator(codePoint) && isRegionalIndicator(previous) && !previousContinues;
    return emojiModifier || pairedFlag || codePoint == zeroWidthJoiner || isOtherGraphemeExtend(codePoint);
}

} // namespace text
