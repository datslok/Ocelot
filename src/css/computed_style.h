#pragma once

#include "base/pixel_buffer.h"
#include "css/system_colors.h"

#include <cstdint>

namespace css {

// https://drafts.csswg.org/css-display-3/#the-display-properties: the values HTML's default rules give. Table boxes
// are laid out as blocks until table layout (phase 4).
enum class Display : std::uint8_t {
    inline_,
    block,
    listItem,
    none,
    table,
    tableCaption,
    tableColumnGroup,
    tableColumn,
    tableHeaderGroup,
    tableRowGroup,
    tableFooterGroup,
    tableRow,
    tableCell,
};

// https://drafts.csswg.org/css-fonts-4/#generic-font-families: the generic families HTML's rules name; family names
// come with the CSS parser.
enum class GenericFamily : std::uint8_t { serif, sansSerif, monospace };

// https://drafts.csswg.org/css-fonts-4/#font-style-prop; oblique comes with the parser.
enum class FontStyle : std::uint8_t { normal, italic };

// https://drafts.csswg.org/css-text-4/#white-space-collapsing and #text-wrap-mode: `white-space`'s two longhands, the
// values HTML's rules give.
enum class WhiteSpaceCollapse : std::uint8_t { collapse, preserve };
enum class TextWrapMode : std::uint8_t { wrap, nowrap };

// https://drafts.csswg.org/css-lists-3/#text-markers: the types HTML's rules give by tag name alone.
enum class ListStyleType : std::uint8_t { disc, decimal };

// A box's four sides in px, physical: HTML's logical margins mapped for horizontal, left-to-right text.
struct BoxSides {
    float top = 0;
    float right = 0;
    float bottom = 0;
    float left = 0;

    bool operator==(const BoxSides&) const = default;
};

// The inherited properties' computed values (https://drafts.csswg.org/css-cascade-5/#inheriting): a child the rules
// leave alone points to its parent's.
struct InheritedStyle {
    GenericFamily fontFamily = GenericFamily::serif;
    // Px, em and larger resolved (https://drafts.csswg.org/css-fonts-4/#font-size-prop).
    float fontSize = 16;
    // Whether the size is still `medium`, the user's default: then monospace takes the monospace default instead, as
    // Chrome and Firefox (docs/research/FIRST_LAYOUT.md). A size set by em or larger is not.
    bool fontSizeIsMedium = true;
    std::uint16_t fontWeight = 400;
    FontStyle fontStyle = FontStyle::normal;
    WhiteSpaceCollapse whiteSpaceCollapse = WhiteSpaceCollapse::collapse;
    TextWrapMode textWrapMode = TextWrapMode::wrap;
    ListStyleType listStyleType = ListStyleType::disc;
    // https://drafts.csswg.org/css-text-3/#tab-size-property: a number of the block's space advances; lengths come
    // with the CSS parser.
    float tabSize = 8;
    // https://drafts.csswg.org/css-color-4/#the-color-property: initial CanvasText, in the page's used scheme, which
    // the resolver sets. Opaque until the parser brings alpha.
    base::Pixel color = canvasTextColor(defaultColorScheme);

    bool operator==(const InheritedStyle&) const = default;
};

// The non-inherited properties' computed values: an element the rules leave alone points to the initial ones.
struct BoxStyle {
    Display display = Display::inline_;
    BoxSides margin = {};
    BoxSides padding = {};

    bool operator==(const BoxStyle&) const = default;
};

// An element's computed style: two shared, immutable groups, inherited apart from not, as Firefox's style structs
// and Ladybird's groups, so an unchanged group is a pointer copy. Owned by the StyleResolver that made it.
struct ComputedStyle {
    const InheritedStyle* inherited = nullptr;
    const BoxStyle* box = nullptr;
    // Its place among its resolver's styles: the sharing cache's key, the same on every run, unlike its address.
    std::uint32_t index = 0;
};

} // namespace css
