#pragma once

#include "css/computed_style.h"
#include "css/style_settings.h"
#include "dom/element.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <unordered_map>

namespace css {

/*
 * Elements' computed styles from HTML's default rules (css/default_style.h) and inheritance, owning every style and
 * group it makes until it goes. Shared as Firefox's style sharing and Blink's matched properties cache: elements of
 * one tag under one parent style get one style, and a group no rule changes is the parent's (inherited) or the
 * initial one (not inherited). Cost: a lookup an element; RAM grows with distinct styles, not elements
 * (docs/research/FIRST_LAYOUT.md). The settings are read as each style is made and must outlive it.
 */
class StyleResolver {
public:
    explicit StyleResolver(const StyleSettings& settings);
    StyleResolver(const StyleResolver&) = delete;
    StyleResolver& operator=(const StyleResolver&) = delete;

    // Every property's initial value, `medium` the settings' default size: the root element's parent style.
    const ComputedStyle& initialStyle() const {
        return styles.front();
    }

    // The element's computed style, its parent's given, which must be this resolver's.
    const ComputedStyle& resolve(const dom::Element& element, const ComputedStyle& parent);

    // Styles made so far, the initial one included.
    std::size_t styleCount() const {
        return styles.size();
    }

private:
    struct CacheKey {
        // The element's tag when HTML's rules name it, else noRules: one key for every element they leave alone.
        std::uint32_t rules;
        std::uint32_t parent;

        bool operator==(const CacheKey&) const = default;
    };
    struct CacheKeyHash {
        std::size_t operator()(const CacheKey& key) const;
    };

    const ComputedStyle& compute(const dom::Element& element, const ComputedStyle& parent);
    float mediumSize(GenericFamily family) const;

    const StyleSettings& settings;
    // Deques, so what a style points to never moves as more are made.
    std::deque<ComputedStyle> styles;
    std::deque<InheritedStyle> inheritedGroups;
    std::deque<BoxStyle> boxGroups;
    // Looked up only, never walked, so its order never shows (CLAUDE.md rule 10).
    std::unordered_map<CacheKey, const ComputedStyle*, CacheKeyHash> cache;
};

} // namespace css
