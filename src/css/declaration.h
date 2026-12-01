#pragma once

#include "css/computed_style.h"

#include <cstdint>
#include <variant>

namespace css {

// The longhand properties computed so far, physical (docs/research/FIRST_LAYOUT.md).
enum class Property : std::uint8_t {
    display,
    marginTop,
    marginRight,
    marginBottom,
    marginLeft,
    paddingTop,
    paddingRight,
    paddingBottom,
    paddingLeft,
    fontFamily,
    fontSize,
    fontWeight,
    fontStyle,
    whiteSpaceCollapse,
    textWrapMode,
    listStyleType,
    tabSize,
};

inline constexpr std::size_t propertyCount = 17;

// https://drafts.csswg.org/css-values-4/#lengths: the units HTML's rules use.
enum class LengthUnit : std::uint8_t { px, em };

struct Length {
    float value = 0;
    LengthUnit unit = LengthUnit::px;
};

// https://drafts.csswg.org/css-values-4/#numbers
struct Number {
    float value = 0;
};

// https://drafts.csswg.org/css-fonts-4/#relative-size-value
enum class RelativeSize : std::uint8_t { larger, smaller };

// https://drafts.csswg.org/css-fonts-4/#font-weight-prop: the keywords HTML's rules use; bold is 700.
enum class FontWeightKeyword : std::uint8_t { bold, bolder };

using Value = std::variant<Display, Length, Number, GenericFamily, RelativeSize, FontWeightKeyword, FontStyle,
                           WhiteSpaceCollapse, TextWrapMode, ListStyleType>;

// A property and its declared value: each property takes its one kind of value, a mismatch the table's bug.
struct Declaration {
    Property property;
    Value value;
};

} // namespace css
