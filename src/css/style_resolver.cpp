#include "css/style_resolver.h"

#include "base/hash.h"
#include "css/declaration.h"
#include "css/default_style.h"

#include <array>
#include <initializer_list>
#include <span>
#include <variant>

namespace css {

namespace {

constexpr std::uint32_t noRules = dom::knownLocalNameCount;
constexpr std::uint32_t anonymousRules = noRules + 1;

// https://drafts.csswg.org/css-fonts-4/#relative-size-value: Chrome's and Firefox's ratio for larger and smaller,
// which CSS Fonts leaves to the browser.
constexpr float relativeSizeRatio = 1.2f;

// https://drafts.csswg.org/css-fonts-4/#relative-weights: bolder's table.
std::uint16_t bolderThan(std::uint16_t parentWeight) {
    if (parentWeight < 350) {
        return 400;
    }
    if (parentWeight < 550) {
        return 700;
    }
    if (parentWeight < 900) {
        return 900;
    }
    return parentWeight;
}

// https://drafts.csswg.org/css-values-4/#font-relative-lengths: em is the element's own font size, or its parent's
// in font-size itself.
float pixels(const Value& value, float emSize) {
    const Length length = std::get<Length>(value);
    return length.unit == LengthUnit::em ? length.value * emSize : length.value;
}

// https://drafts.csswg.org/css-cascade-5/#cascaded: each property's last declared value, the one that wins among
// declarations of one origin and specificity; null where none is declared.
using Cascaded = std::array<const Value*, propertyCount>;

// The sheets in order of appearance, one origin, so a later sheet's declaration wins.
Cascaded cascade(std::initializer_list<std::span<const Declaration>> sheets) {
    Cascaded cascaded{};
    for (const std::span<const Declaration> declarations : sheets) {
        for (const Declaration& declaration : declarations) {
            cascaded[static_cast<std::size_t>(declaration.property)] = &declaration.value;
        }
    }
    return cascaded;
}

const Value* declared(const Cascaded& cascaded, Property property) {
    return cascaded[static_cast<std::size_t>(property)];
}

// The value declared for the property, else the one given.
template <typename T>
T declaredOr(const Cascaded& cascaded, Property property, T otherwise) {
    const Value* value = declared(cascaded, property);
    return value != nullptr ? std::get<T>(*value) : otherwise;
}

float declaredPixelsOr(const Cascaded& cascaded, Property property, float emSize, float otherwise) {
    const Value* value = declared(cascaded, property);
    return value != nullptr ? pixels(*value, emSize) : otherwise;
}

std::uint16_t computedWeight(const Cascaded& cascaded, std::uint16_t parentWeight) {
    const Value* value = declared(cascaded, Property::fontWeight);
    if (value == nullptr) {
        return parentWeight;
    }
    return std::get<FontWeightKeyword>(*value) == FontWeightKeyword::bold ? 700 : bolderThan(parentWeight);
}

BoxSides declaredSides(const Cascaded& cascaded, std::array<Property, 4> sides, float emSize, BoxSides otherwise) {
    return {.top = declaredPixelsOr(cascaded, sides[0], emSize, otherwise.top),
            .right = declaredPixelsOr(cascaded, sides[1], emSize, otherwise.right),
            .bottom = declaredPixelsOr(cascaded, sides[2], emSize, otherwise.bottom),
            .left = declaredPixelsOr(cascaded, sides[3], emSize, otherwise.left)};
}

} // namespace

std::size_t StyleResolver::CacheKeyHash::operator()(const CacheKey& key) const {
    base::Fnv1aHash hash;
    hash.add(key.rules);
    hash.add(key.parent);
    return static_cast<std::size_t>(hash.value);
}

StyleResolver::StyleResolver(const StyleSettings& styleSettings, ColorScheme scheme) : settings(styleSettings) {
    InheritedStyle& inherited = inheritedGroups.emplace_back();
    inherited.fontSize = mediumSize(GenericFamily::serif);
    inherited.color = canvasTextColor(scheme);
    const BoxStyle& box = boxGroups.emplace_back();
    addStyle(&inherited, &box);
    anonymousBlockBox = &boxGroups.emplace_back(BoxStyle{.display = Display::block});
}

const ComputedStyle& StyleResolver::anonymousBlock(const ComputedStyle& parent) {
    return cached({.rules = anonymousRules, .parent = parent.index},
                  [&] { return &addStyle(parent.inherited, anonymousBlockBox); });
}

const ComputedStyle& StyleResolver::resolve(const dom::Element& element, const ComputedStyle& parent) {
    const bool hasRules = !defaultDeclarations(element).empty() || !viewSourceDeclarations(element).empty();
    return cached(
        {.rules = hasRules ? static_cast<std::uint32_t>(element.localName()) : noRules, .parent = parent.index},
        [&] { return &compute(element, parent); });
}

template <typename Make>
const ComputedStyle& StyleResolver::cached(CacheKey key, Make make) {
    if (const auto found = cache.find(key); found != cache.end()) {
        return *found->second;
    }
    const ComputedStyle* style = make();
    cache.emplace(key, style);
    return *style;
}

const ComputedStyle& StyleResolver::addStyle(const InheritedStyle* inherited, const BoxStyle* box) {
    return styles.emplace_back(
        ComputedStyle{.inherited = inherited, .box = box, .index = static_cast<std::uint32_t>(styles.size())});
}

// `medium` in the family: the monospace size for monospace, as Chrome and Firefox (docs/research/FIRST_LAYOUT.md).
float StyleResolver::mediumSize(GenericFamily family) const {
    const double size = family == GenericFamily::monospace ? settings.monospaceFontSize : settings.defaultFontSize;
    return static_cast<float>(size);
}

// https://drafts.csswg.org/css-cascade-5/#value-stages: cascaded, then computed, inherited properties taking the
// parent's computed value where nothing is declared.
const ComputedStyle& StyleResolver::compute(const dom::Element& element, const ComputedStyle& parent) {
    const Cascaded cascaded = cascade({defaultDeclarations(element), viewSourceDeclarations(element)});
    const InheritedStyle& from = *parent.inherited;
    InheritedStyle inherited{
        .fontFamily = declaredOr(cascaded, Property::fontFamily, from.fontFamily),
        .fontSize = from.fontSize,
        .fontSizeIsMedium = from.fontSizeIsMedium,
        .fontWeight = computedWeight(cascaded, from.fontWeight),
        .fontStyle = declaredOr(cascaded, Property::fontStyle, from.fontStyle),
        .whiteSpaceCollapse = declaredOr(cascaded, Property::whiteSpaceCollapse, from.whiteSpaceCollapse),
        .textWrapMode = declaredOr(cascaded, Property::textWrapMode, from.textWrapMode),
        .listStyleType = declaredOr(cascaded, Property::listStyleType, from.listStyleType),
        .tabSize = declaredOr(cascaded, Property::tabSize, Number{.value = from.tabSize}).value,
        .color = from.color,
    };
    // Font size before the lengths, whose em it is.
    if (const Value* size = declared(cascaded, Property::fontSize)) {
        inherited.fontSizeIsMedium = false;
        if (const RelativeSize* relative = std::get_if<RelativeSize>(size)) {
            inherited.fontSize = *relative == RelativeSize::larger ? from.fontSize * relativeSizeRatio
                                                                   : from.fontSize / relativeSizeRatio;
        } else {
            inherited.fontSize = pixels(*size, from.fontSize);
        }
    } else if (from.fontSizeIsMedium) {
        inherited.fontSize = mediumSize(inherited.fontFamily);
    }
    const BoxStyle& initialBox = *initialStyle().box;
    const float emSize = inherited.fontSize;
    const BoxStyle box{
        .display = declaredOr(cascaded, Property::display, initialBox.display),
        .margin = declaredSides(
            cascaded, {Property::marginTop, Property::marginRight, Property::marginBottom, Property::marginLeft},
            emSize, initialBox.margin),
        .padding = declaredSides(
            cascaded, {Property::paddingTop, Property::paddingRight, Property::paddingBottom, Property::paddingLeft},
            emSize, initialBox.padding),
    };
    const InheritedStyle* inheritedGroup = inherited == from ? &from : &inheritedGroups.emplace_back(inherited);
    const BoxStyle* boxGroup = box == initialBox ? &initialBox : &boxGroups.emplace_back(box);
    return addStyle(inheritedGroup, boxGroup);
}

} // namespace css
