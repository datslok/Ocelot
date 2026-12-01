#include "test.h"

#include "css/color_scheme.h"
#include "dom/document.h"
#include "dom/element.h"

#include <optional>
#include <string>
#include <vector>

// A page's colour scheme (docs/research/COLOR_SCHEME.md, VIEW_SOURCE.md): color-scheme's values
// (https://drafts.csswg.org/css-color-adjust-1/#color-scheme-prop), the used scheme
// (https://drafts.csswg.org/css-color-adjust-1/#color-scheme-resolution) and HTML's meta rule
// (https://html.spec.whatwg.org/multipage/semantics.html#meta-color-scheme).

namespace {

using css::ColorScheme;
using css::ColorSchemeSupport;
using dom::LocalName;

constexpr ColorScheme light = ColorScheme::light;
constexpr ColorScheme dark = ColorScheme::dark;

ColorSchemeSupport supporting(std::vector<ColorScheme> schemes, bool soleSupport = false) {
    return {.schemes = std::move(schemes), .soleSupport = soleSupport};
}

// The support a value parses to; none when it is normal or invalid, which isNormal and isValid tell apart.
std::optional<ColorSchemeSupport> supportOf(std::u16string_view text) {
    const std::optional<css::ColorSchemeValue> value = css::parseColorScheme(text);
    if (!value || value->normal) {
        return std::nullopt;
    }
    return value->support;
}

bool isValid(std::u16string_view text) {
    return css::parseColorScheme(text).has_value();
}

bool isNormal(std::u16string_view text) {
    const std::optional<css::ColorSchemeValue> value = css::parseColorScheme(text);
    return value && value->normal;
}

// A meta with the attributes given, appended to parent; a null value leaves the attribute out.
dom::Element& appendMeta(dom::Node& parent, const char16_t* name, const char16_t* content,
                         dom::Namespace namespaceUri = dom::Namespace::html) {
    dom::Element& meta = parent.nodeDocument().createElement(namespaceUri, LocalName::meta);
    if (name != nullptr) {
        meta.appendAttribute({.localName = LocalName::name, .value = name});
    }
    if (content != nullptr) {
        meta.appendAttribute({.localName = LocalName::content, .value = content});
    }
    dom::append(meta, parent);
    return meta;
}

// html with an empty head and body, the metas to go in either.
struct Page {
    dom::Document document;
    dom::Element* head = nullptr;
    dom::Element* body = nullptr;

    Page() {
        dom::Element& root = document.createElement(dom::Namespace::html, LocalName::html);
        dom::append(root, document);
        head = &document.createElement(dom::Namespace::html, LocalName::head);
        dom::append(*head, root);
        body = &document.createElement(dom::Namespace::html, LocalName::body);
        dom::append(*body, root);
    }
};

} // namespace

// normal | [ light | dark | <custom-ident> ]+ && only?: keywords in any case, schemes in their order, white space
// between.
TEST(colorSchemeParsesSchemesInOrder) {
    CHECK(isNormal(u"normal"));
    CHECK(isNormal(u" NORMAL "));
    CHECK(supportOf(u"light dark") == supporting({light, dark}));
    CHECK(supportOf(u"dark light") == supporting({dark, light}));
    CHECK(supportOf(u"\tDark\n light\r\f") == supporting({dark, light}));
    // Repeating a keyword is valid and changes nothing.
    CHECK(supportOf(u"light light") == supporting({light, light}));
}

// only, at either end, flags sole support.
TEST(colorSchemeParsesOnly) {
    CHECK(supportOf(u"only light") == supporting({light}, true));
    CHECK(supportOf(u"dark light ONLY") == supporting({dark, light}, true));
    CHECK(!isValid(u"only"));
    CHECK(!isValid(u"light only dark"));
    CHECK(!isValid(u"only light only"));
}

// A <custom-ident> is valid and means nothing: the UA supports no such scheme.
TEST(colorSchemeKeepsOnlySchemesItSupports) {
    CHECK(supportOf(u"sepia dark") == supporting({dark}));
    CHECK(supportOf(u"-x-sepia _b --c") == supporting({}));
    CHECK(supportOf(u"\u00E9t\u00E9 light") == supporting({light}));
}

// Not the grammar: nothing, normal with more, punctuation, an ident starting with a digit, the CSS-wide keywords and
// default, which are not <custom-ident>s.
TEST(colorSchemeRefusesWhatIsNotTheGrammar) {
    for (const std::u16string_view text :
         {u"", u"  ", u"normal light", u"light normal", u"light, dark", u"light;", u"1light", u"-1x", u"inherit",
          u"light initial", u"unset", u"revert", u"revert-layer", u"default", u"\"light\""}) {
        CHECK(!isValid(text));
    }
}

// The steps in order: no support or none supported is the UA's default, light; no preference takes the first; a
// preference supported wins, even over only; only then takes the first; else the first.
TEST(usedColorSchemeFollowsTheSteps) {
    CHECK(css::usedColorScheme(std::nullopt, dark) == light);
    CHECK(css::usedColorScheme(supporting({}), dark) == light);
    CHECK(css::usedColorScheme(supporting({dark, light}), std::nullopt) == dark);
    CHECK(css::usedColorScheme(supporting({light, dark}), dark) == dark);
    CHECK(css::usedColorScheme(supporting({light, dark}), light) == light);
    CHECK(css::usedColorScheme(supporting({light, dark}, true), dark) == dark);
    CHECK(css::usedColorScheme(supporting({dark}, true), light) == dark);
    CHECK(css::usedColorScheme(supporting({light}), dark) == light);
}

TEST(pageWithoutMetaSupportsNoScheme) {
    const Page page;
    CHECK(!css::pageSupportedColorSchemes(page.document).has_value());
}

// The first candidate in tree order whose content is valid: one without content, an invalid one and one of another
// name are passed over; the name in any case; in the body too.
TEST(pageSupportedSchemesComeFromTheFirstValidMeta) {
    Page page;
    appendMeta(*page.head, u"color-scheme", nullptr);
    appendMeta(*page.head, u"Color-Scheme", u"light, dark");
    appendMeta(*page.head, u"theme-color", u"dark");
    appendMeta(*page.body, u"COLOR-SCHEME", u"dark only");
    appendMeta(*page.body, u"color-scheme", u"light");
    CHECK(css::pageSupportedColorSchemes(page.document) == supporting({dark}, true));
}

// A valid normal ends the search: the page then supports no scheme, whatever metas follow.
TEST(pageMetaOfNormalSupportsNoScheme) {
    Page page;
    appendMeta(*page.head, u"color-scheme", u"normal");
    appendMeta(*page.head, u"color-scheme", u"light dark");
    CHECK(!css::pageSupportedColorSchemes(page.document).has_value());
}

// Only HTML's meta: an SVG element named meta is not one.
TEST(pageSupportedSchemesIgnoreOtherNamespaces) {
    Page page;
    appendMeta(*page.body, u"color-scheme", u"dark", dom::Namespace::svg);
    CHECK(!css::pageSupportedColorSchemes(page.document).has_value());
}
