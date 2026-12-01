#pragma once

#include "css/system_colors.h"
#include "dom/document.h"

#include <optional>
#include <string_view>
#include <vector>

// A page's colour scheme (docs/research/COLOR_SCHEME.md): what it says it supports, and the scheme it is painted in.
namespace css {

// https://drafts.csswg.org/css-color-adjust-1/#color-scheme-support: the schemes listed, in order, of those Ocelot
// supports (a <custom-ident> names none, so it is left out), and whether only flags sole support.
struct ColorSchemeSupport {
    std::vector<ColorScheme> schemes;
    bool soleSupport = false;

    bool operator==(const ColorSchemeSupport&) const = default;
};

// color-scheme's computed value (https://drafts.csswg.org/css-color-adjust-1/#color-scheme-prop): normal, or a
// support.
struct ColorSchemeValue {
    bool normal = true;
    ColorSchemeSupport support;
};

// color-scheme's grammar, normal | [ light | dark | <custom-ident> ]+ && only?, matched against text; nothing when it
// does not match. Split at CSS white space until the CSS parser brings its tokenizer: no comments or escapes yet.
std::optional<ColorSchemeValue> parseColorScheme(std::u16string_view text);

// https://drafts.csswg.org/css-color-adjust-1/#color-scheme-resolution, with the user's preference, or none. Step 5's
// overriding preference waits for forced darkening (ROADMAP.md, phase 11), and nothing reads step 1's note that the
// scheme was defaulted until then.
ColorScheme usedColorScheme(const std::optional<ColorSchemeSupport>& support, std::optional<ColorScheme> preference);

// https://html.spec.whatwg.org/multipage/semantics.html#meta-color-scheme: the first meta named color-scheme in tree
// order whose content is a valid value; nothing without one, or when it is normal. Run once a page is parsed; the
// spec's rerun when a meta is inserted, removed or changed comes with scripts. Cost: a walk of the tree up to that
// meta, the whole tree without one.
std::optional<ColorSchemeSupport> pageSupportedColorSchemes(const dom::Document& document);

} // namespace css
