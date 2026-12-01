#include "css/color_scheme.h"

#include "base/ascii.h"
#include "dom/element.h"

#include <algorithm>
#include <array>
#include <utility>

namespace css {

namespace {

// https://drafts.csswg.org/css-syntax-3/#whitespace, CR and FF included as preprocessing turns them into LF.
bool isCssWhiteSpace(char16_t character) {
    return character == u' ' || character == u'\t' || character == u'\n' || character == u'\r' || character == u'\f';
}

std::vector<std::u16string_view> splitAtWhiteSpace(std::u16string_view text) {
    std::vector<std::u16string_view> words;
    std::size_t start = 0;
    while (start < text.size()) {
        if (isCssWhiteSpace(text[start])) {
            ++start;
            continue;
        }
        std::size_t end = start;
        while (end < text.size() && !isCssWhiteSpace(text[end])) {
            ++end;
        }
        words.push_back(text.substr(start, end - start));
        start = end;
    }
    return words;
}

// https://drafts.csswg.org/css-syntax-3/#ident-start-code-point; every UTF-16 unit of a non-ASCII code point is one.
bool isIdentStart(char16_t character) {
    return base::isAsciiAlpha(character) || character == u'_' || character >= 0x80;
}

// https://drafts.csswg.org/css-syntax-3/#ident-code-point
bool isIdentCharacter(char16_t character) {
    return isIdentStart(character) || base::isAsciiDigit(character) || character == u'-';
}

// https://drafts.csswg.org/css-syntax-3/#would-start-an-identifier without escapes, then ident code points to the end.
bool isIdentifier(std::u16string_view word) {
    std::u16string_view rest = word;
    if (rest.starts_with(u"--")) {
        rest.remove_prefix(2);
    } else {
        if (rest.starts_with(u'-')) {
            rest.remove_prefix(1);
        }
        if (rest.empty() || !isIdentStart(rest.front())) {
            return false;
        }
    }
    return std::ranges::all_of(rest, isIdentCharacter);
}

bool isKeyword(std::u16string_view word, std::u16string_view keyword) {
    return base::equalsIgnoringAsciiCase(word, keyword);
}

// https://drafts.csswg.org/css-values-4/#custom-idents excludes the CSS-wide keywords and default, and color-scheme's
// own keywords are not one in it (https://drafts.csswg.org/css-color-adjust-1/#color-scheme-prop).
bool isCustomIdent(std::u16string_view word) {
    constexpr std::array<std::u16string_view, 10> excluded = {u"initial",      u"inherit", u"unset",  u"revert",
                                                              u"revert-layer", u"default", u"normal", u"light",
                                                              u"dark",         u"only"};
    return isIdentifier(word) &&
           std::ranges::none_of(excluded, [word](std::u16string_view keyword) { return isKeyword(word, keyword); });
}

} // namespace

std::optional<ColorSchemeValue> parseColorScheme(std::u16string_view text) {
    std::vector<std::u16string_view> words = splitAtWhiteSpace(text);
    if (words.size() == 1 && isKeyword(words.front(), u"normal")) {
        return ColorSchemeValue{.normal = true, .support = {}};
    }
    ColorSchemeSupport support;
    // && makes the list and only a group each, in either order: only at the front or the back.
    if (!words.empty() && isKeyword(words.front(), u"only")) {
        support.soleSupport = true;
        words.erase(words.begin());
    } else if (!words.empty() && isKeyword(words.back(), u"only")) {
        support.soleSupport = true;
        words.pop_back();
    }
    if (words.empty()) {
        return std::nullopt;
    }
    for (const std::u16string_view word : words) {
        if (isKeyword(word, u"light")) {
            support.schemes.push_back(ColorScheme::light);
        } else if (isKeyword(word, u"dark")) {
            support.schemes.push_back(ColorScheme::dark);
        } else if (!isCustomIdent(word)) {
            return std::nullopt;
        }
    }
    return ColorSchemeValue{.normal = false, .support = std::move(support)};
}

ColorScheme usedColorScheme(const std::optional<ColorSchemeSupport>& support, std::optional<ColorScheme> preference) {
    // 1. No support, or none Ocelot supports (custom idents are left out when parsed): the UA default.
    if (!support || support->schemes.empty()) {
        return defaultColorScheme;
    }
    const ColorScheme first = support->schemes.front();
    // 2. No preference: the first supported.
    if (!preference) {
        return first;
    }
    // 3. The preference, when supported.
    if (std::ranges::contains(support->schemes, *preference)) {
        return *preference;
    }
    // 4. Sole support gives the first supported, and so does 6 otherwise; 5, an overriding preference, waits for
    // forced darkening.
    return first;
}

std::optional<ColorSchemeSupport> pageSupportedColorSchemes(const dom::Document& document) {
    // 1. Candidates: meta elements in the document tree, in tree order, named color-scheme in any ASCII case, with a
    // content attribute. A template's contents are not in the tree, so the walk never meets them.
    for (const dom::Node* node = &document; node != nullptr; node = dom::nextInTreeOrder(*node, document)) {
        const dom::Element* element = node->as<dom::Element>();
        if (element == nullptr || !element->is(dom::Namespace::html, dom::LocalName::meta)) {
            continue;
        }
        const dom::Attribute* name = element->findAttribute(dom::Namespace::none, dom::LocalName::name);
        const dom::Attribute* content = element->findAttribute(dom::Namespace::none, dom::LocalName::content);
        if (name == nullptr || content == nullptr || !base::equalsIgnoringAsciiCase(name->value, u"color-scheme")) {
            continue;
        }
        // 2.1 and 2.2: the content parsed; the first valid value is returned.
        std::optional<ColorSchemeValue> parsed = parseColorScheme(content->value);
        if (!parsed) {
            continue;
        }
        // normal is the page opting into no scheme: no support.
        if (parsed->normal) {
            return std::nullopt;
        }
        return std::move(parsed->support);
    }
    // 3. None: null.
    return std::nullopt;
}

} // namespace css
