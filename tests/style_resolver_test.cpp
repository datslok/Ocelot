#include "test.h"

#include "base/pixel_buffer.h"
#include "css/computed_style.h"
#include "css/style_resolver.h"
#include "css/style_settings.h"
#include "css/system_colors.h"
#include "dom/document.h"

#include <initializer_list>
#include <vector>

// Computed style from HTML's default rules
// (https://html.spec.whatwg.org/multipage/rendering.html#non-replaced-elements) matched by tag name, with inheritance
// and em resolved (docs/research/FIRST_LAYOUT.md).

namespace {

using css::Display;
using css::GenericFamily;
using dom::LocalName;

// Each element's style down a chain of nested HTML elements, the first a child of the document.
class StyleChain {
public:
    explicit StyleChain(std::initializer_list<LocalName> names, const css::StyleSettings& settings = {})
        : resolver(settings) {
        const css::ComputedStyle* parent = &resolver.initialStyle();
        dom::Node* parentNode = &document;
        for (const LocalName name : names) {
            dom::Element& element = document.createElement(dom::Namespace::html, name);
            dom::append(element, *parentNode);
            parent = &resolver.resolve(element, *parent);
            styles.push_back(parent);
            parentNode = &element;
        }
    }

    const css::ComputedStyle& last() const {
        return *styles.back();
    }
    const css::ComputedStyle& at(std::size_t index) const {
        return *styles.at(index);
    }

    dom::Document document;
    css::StyleResolver resolver;
    std::vector<const css::ComputedStyle*> styles;
};

} // namespace

// https://drafts.csswg.org/css-display-3/, css-fonts-4, css-text-4: what an element no rule names gets.
TEST(styleResolverGivesInitialValuesToAnElementWithNoRules) {
    const StyleChain chain({LocalName::span});
    const css::ComputedStyle& style = chain.last();
    CHECK(style.box->display == Display::inline_);
    CHECK(style.inherited->fontFamily == GenericFamily::serif);
    CHECK_EQUAL(style.inherited->fontSize, 16.0f);
    CHECK_EQUAL(style.inherited->fontWeight, 400);
    CHECK(style.inherited->fontStyle == css::FontStyle::normal);
    CHECK(style.inherited->whiteSpaceCollapse == css::WhiteSpaceCollapse::collapse);
    CHECK(style.inherited->textWrapMode == css::TextWrapMode::wrap);
    CHECK(style.box->margin == css::BoxSides{});
    CHECK(style.box->padding == css::BoxSides{});
}

// https://drafts.csswg.org/css-color-4/#the-color-property: initial CanvasText in the page's scheme, light for a page
// that declares none, inherited down the tree.
TEST(styleResolverGivesTextTheCanvasTextColour) {
    const StyleChain chain({LocalName::html, LocalName::body, LocalName::p});
    CHECK_EQUAL(chain.at(0).inherited->color, css::canvasTextColor(css::ColorScheme::light));
    CHECK_EQUAL(chain.last().inherited->color, css::canvasTextColor(css::ColorScheme::light));
}

// §15.3.1
TEST(styleResolverHidesTheHiddenElements) {
    for (const LocalName name : {LocalName::head, LocalName::script, LocalName::style, LocalName::title,
                                 LocalName::template_, LocalName::meta}) {
        const StyleChain chain({LocalName::html, name});
        CHECK(chain.last().box->display == Display::none);
    }
}

// §15.3.2: html and body blocks; body's 8 px when no attribute gives its margins.
TEST(styleResolverGivesBodyItsEightPixelMargins) {
    const StyleChain chain({LocalName::html, LocalName::body});
    CHECK(chain.at(0).box->display == Display::block);
    CHECK(chain.last().box->display == Display::block);
    CHECK(chain.last().box->margin == (css::BoxSides{.top = 8, .right = 8, .bottom = 8, .left = 8}));
}

// §15.3.3: margin-block 1em on p, in the paragraph's own font size.
TEST(styleResolverGivesParagraphsOneEmAboveAndBelow) {
    const StyleChain chain({LocalName::html, LocalName::body, LocalName::p});
    CHECK(chain.last().box->display == Display::block);
    CHECK(chain.last().box->margin == (css::BoxSides{.top = 16, .bottom = 16}));
}

// §15.3.3: margin-inline 40px.
TEST(styleResolverIndentsBlockquotes) {
    const StyleChain chain({LocalName::body, LocalName::blockquote});
    CHECK(chain.last().box->margin == (css::BoxSides{.top = 16, .right = 40, .bottom = 16, .left = 40}));
}

// §15.3.6: :heading(1), its em margins in its own 32 px.
TEST(styleResolverSizesHeadings) {
    const StyleChain h1({LocalName::body, LocalName::h1});
    CHECK_EQUAL(h1.last().inherited->fontSize, 32.0f);
    CHECK_EQUAL(h1.last().inherited->fontWeight, 700);
    CHECK_EQUAL(h1.last().box->margin.top, 0.67f * 32.0f);
    CHECK_EQUAL(h1.last().box->margin.bottom, 0.67f * 32.0f);
    const StyleChain h4({LocalName::body, LocalName::h4});
    CHECK_EQUAL(h4.last().inherited->fontSize, 16.0f);
    CHECK_EQUAL(h4.last().box->margin.top, 1.33f * 16.0f);
    const StyleChain h6({LocalName::body, LocalName::h6});
    CHECK_EQUAL(h6.last().inherited->fontSize, 0.67f * 16.0f);
    CHECK_EQUAL(h6.last().box->margin.top, 2.33f * (0.67f * 16.0f));
}

// em in font-size is the parent's: an h1 inside an h1 doubles again.
TEST(styleResolverResolvesFontSizeEmAgainstTheParent) {
    const StyleChain chain({LocalName::body, LocalName::h1, LocalName::h1});
    CHECK_EQUAL(chain.last().inherited->fontSize, 64.0f);
}

// §15.3.3's pre, in the monospace size (13 px, Chrome's and Firefox's) while the size is still medium.
TEST(styleResolverGivesPreTheMonospaceSize) {
    const StyleChain chain({LocalName::body, LocalName::pre});
    const css::ComputedStyle& pre = chain.last();
    CHECK(pre.inherited->fontFamily == GenericFamily::monospace);
    CHECK_EQUAL(pre.inherited->fontSize, 13.0f);
    CHECK(pre.inherited->whiteSpaceCollapse == css::WhiteSpaceCollapse::preserve);
    CHECK(pre.inherited->textWrapMode == css::TextWrapMode::nowrap);
    CHECK(pre.box->margin == (css::BoxSides{.top = 13, .bottom = 13}));
}

// §15.3.4's code: 13 px under body, whose size is medium; a heading's 32 px stays, no longer medium.
TEST(styleResolverKeepsASizeNotMediumForMonospace) {
    const StyleChain inBody({LocalName::body, LocalName::code});
    CHECK_EQUAL(inBody.last().inherited->fontSize, 13.0f);
    const StyleChain inHeading({LocalName::body, LocalName::h1, LocalName::code});
    CHECK_EQUAL(inHeading.last().inherited->fontSize, 32.0f);
    // Text after the code is back in the body's family and size, inherited from the body, not the code.
    CHECK_EQUAL(inBody.at(0).inherited->fontSize, 16.0f);
}

// §15.3.4: bolder of 400 is 700, of 700 is 900 (https://drafts.csswg.org/css-fonts-4/#relative-weights).
TEST(styleResolverMakesBoldBolder) {
    const StyleChain chain({LocalName::body, LocalName::b, LocalName::strong});
    CHECK_EQUAL(chain.at(1).inherited->fontWeight, 700);
    CHECK_EQUAL(chain.last().inherited->fontWeight, 900);
    const StyleChain heading({LocalName::body, LocalName::h2, LocalName::b});
    CHECK_EQUAL(heading.last().inherited->fontWeight, 900);
}

// §15.3.4 and §15.3.3's address.
TEST(styleResolverItalicises) {
    for (const LocalName name : {LocalName::em, LocalName::i, LocalName::cite, LocalName::dfn, LocalName::var}) {
        const StyleChain chain({LocalName::body, name});
        CHECK(chain.last().inherited->fontStyle == css::FontStyle::italic);
        CHECK(chain.last().box->display == Display::inline_);
    }
    const StyleChain address({LocalName::body, LocalName::address});
    CHECK(address.last().inherited->fontStyle == css::FontStyle::italic);
    CHECK(address.last().box->display == Display::block);
}

// §15.3.4: big larger, small and sub smaller, by CSS Fonts' ratio of 1.2.
TEST(styleResolverScalesBigAndSmall) {
    const StyleChain big({LocalName::body, LocalName::big});
    CHECK_EQUAL(big.last().inherited->fontSize, 16.0f * 1.2f);
    const StyleChain small({LocalName::body, LocalName::small});
    CHECK_EQUAL(small.last().inherited->fontSize, 16.0f / 1.2f);
    const StyleChain sub({LocalName::body, LocalName::sub});
    CHECK_EQUAL(sub.last().inherited->fontSize, 16.0f / 1.2f);
    // No longer medium: monospace inside small keeps small's size.
    const StyleChain code({LocalName::body, LocalName::small, LocalName::code});
    CHECK_EQUAL(code.last().inherited->fontSize, 16.0f / 1.2f);
}

// §15.3.4's nobr.
TEST(styleResolverKeepsNobrOnOneLine) {
    const StyleChain chain({LocalName::body, LocalName::nobr});
    CHECK(chain.last().inherited->textWrapMode == css::TextWrapMode::nowrap);
    CHECK(chain.last().inherited->whiteSpaceCollapse == css::WhiteSpaceCollapse::collapse);
}

// §15.3.6.
TEST(styleResolverMakesSectionsBlocks) {
    for (const LocalName name : {LocalName::article, LocalName::aside, LocalName::hgroup, LocalName::nav,
                                 LocalName::section, LocalName::div, LocalName::main, LocalName::header}) {
        const StyleChain chain({LocalName::body, name});
        CHECK(chain.last().box->display == Display::block);
    }
}

// §15.3.7.
TEST(styleResolverStylesLists) {
    const StyleChain unordered({LocalName::body, LocalName::ul, LocalName::li});
    CHECK(unordered.at(1).box->display == Display::block);
    CHECK(unordered.at(1).box->margin == (css::BoxSides{.top = 16, .bottom = 16}));
    CHECK(unordered.at(1).box->padding == (css::BoxSides{.left = 40}));
    CHECK(unordered.last().box->display == Display::listItem);
    CHECK(unordered.last().inherited->listStyleType == css::ListStyleType::disc);
    const StyleChain ordered({LocalName::body, LocalName::ol, LocalName::li});
    CHECK(ordered.last().inherited->listStyleType == css::ListStyleType::decimal);
    const StyleChain definitions({LocalName::body, LocalName::dl, LocalName::dd});
    CHECK(definitions.last().box->margin == (css::BoxSides{.left = 40}));
}

// §15.3.8: the displays and th's weight; laid out as blocks until table layout (phase 4).
TEST(styleResolverGivesTablesTheirDisplays) {
    const StyleChain chain({LocalName::body, LocalName::table, LocalName::tbody, LocalName::tr, LocalName::th});
    CHECK(chain.at(1).box->display == Display::table);
    CHECK(chain.at(2).box->display == Display::tableRowGroup);
    CHECK(chain.at(3).box->display == Display::tableRow);
    CHECK(chain.last().box->display == Display::tableCell);
    CHECK_EQUAL(chain.last().inherited->fontWeight, 700);
    CHECK(chain.last().box->padding == (css::BoxSides{.top = 1, .right = 1, .bottom = 1, .left = 1}));
}

// HTML's rules are for HTML elements: an SVG element named like one gets none.
TEST(styleResolverLeavesOtherNamespacesUnstyled) {
    dom::Document document;
    css::StyleResolver resolver({});
    const dom::Element& svgTitle = document.createElement(dom::Namespace::svg, LocalName::title);
    CHECK(resolver.resolve(svgTitle, resolver.initialStyle()).box->display == Display::inline_);
}

// The user's default sizes, the settings' (Chrome's and Firefox's 16 and 13 px by default).
TEST(styleResolverTakesTheDefaultSizesFromTheSettings) {
    const StyleChain chain({LocalName::body, LocalName::p, LocalName::code},
                           {.defaultFontSize = 20, .monospaceFontSize = 10});
    CHECK(chain.at(1).box->margin == (css::BoxSides{.top = 20, .bottom = 20}));
    CHECK_EQUAL(chain.last().inherited->fontSize, 10.0f);
}

// Siblings of one tag under one parent style share one style, and a group nothing changed is the parent's or the
// initial one: memory grows with distinct styles, not elements.
TEST(styleResolverSharesStyles) {
    dom::Document document;
    css::StyleResolver resolver({});
    dom::Element& body = document.createElement(dom::Namespace::html, LocalName::body);
    const css::ComputedStyle& bodyStyle = resolver.resolve(body, resolver.initialStyle());
    dom::Element& first = document.createElement(dom::Namespace::html, LocalName::p);
    dom::Element& second = document.createElement(dom::Namespace::html, LocalName::p);
    dom::append(first, body);
    dom::append(second, body);
    CHECK(&resolver.resolve(first, bodyStyle) == &resolver.resolve(second, bodyStyle));
    const css::ComputedStyle& paragraph = resolver.resolve(first, bodyStyle);
    CHECK(paragraph.inherited == bodyStyle.inherited);
    dom::Element& span = document.createElement(dom::Namespace::html, LocalName::span);
    dom::append(span, first);
    const css::ComputedStyle& spanStyle = resolver.resolve(span, paragraph);
    CHECK(spanStyle.inherited == paragraph.inherited);
    CHECK(spanStyle.box == resolver.initialStyle().box);
    CHECK_EQUAL(resolver.styleCount(), 4u);
}

// https://drafts.csswg.org/css-cascade-5/#inheriting: a span inside pre keeps its family, size and white space.
TEST(styleResolverInheritsIntoElementsWithNoRules) {
    const StyleChain chain({LocalName::body, LocalName::pre, LocalName::span});
    const css::InheritedStyle& span = *chain.last().inherited;
    CHECK(span.fontFamily == GenericFamily::monospace);
    CHECK_EQUAL(span.fontSize, 13.0f);
    CHECK(span.whiteSpaceCollapse == css::WhiteSpaceCollapse::preserve);
    CHECK(chain.last().box->margin == css::BoxSides{});
}

// bold is 700 whatever the parent's weight; bolder would make a heading inside b 900.
TEST(styleResolverKeepsBoldAtSevenHundred) {
    const StyleChain chain({LocalName::body, LocalName::b, LocalName::h1});
    CHECK_EQUAL(chain.last().inherited->fontWeight, 700);
}

// color's initial value is CanvasText in the page's used scheme
// (https://drafts.csswg.org/css-color-4/#the-color-property): black in light, white in dark, inherited down.
TEST(styleResolverColoursTextInThePagesScheme) {
    CHECK_EQUAL(css::StyleResolver({}).initialStyle().inherited->color, css::canvasTextColor(css::ColorScheme::light));
    dom::Document document;
    css::StyleResolver resolver({}, css::ColorScheme::dark);
    CHECK_EQUAL(resolver.initialStyle().inherited->color, base::rgb(0xFF, 0xFF, 0xFF));
    const dom::Element& paragraph = document.createElement(dom::Namespace::html, LocalName::p);
    CHECK_EQUAL(resolver.resolve(paragraph, resolver.initialStyle()).inherited->color, base::rgb(0xFF, 0xFF, 0xFF));
}

// https://drafts.csswg.org/css-text-3/#tab-size-property: initial 8, inherited; a pre in a page keeps 8.
TEST(styleResolverGivesTabSizeEight) {
    const StyleChain chain({LocalName::html, LocalName::body, LocalName::pre, LocalName::span});
    CHECK_EQUAL(chain.at(0).inherited->tabSize, 8.0f);
    CHECK_EQUAL(chain.last().inherited->tabSize, 8.0f);
}

// A view-source document's own sheet, after HTML's (Chromium's view-source.css, docs/research/TAB_STOPS.md): its pre
// takes tab-size 4, inherited inside; the rest of it, and a page's pre, keep 8.
TEST(styleResolverGivesViewSourcesPreTabSizeFour) {
    dom::Document document;
    document.setViewSource();
    css::StyleResolver resolver({});
    dom::Element& body = document.createElement(dom::Namespace::html, LocalName::body);
    dom::Element& pre = document.createElement(dom::Namespace::html, LocalName::pre);
    dom::Element& span = document.createElement(dom::Namespace::html, LocalName::span);
    dom::append(body, document);
    dom::append(pre, body);
    dom::append(span, pre);
    const css::ComputedStyle& bodyStyle = resolver.resolve(body, resolver.initialStyle());
    const css::ComputedStyle& preStyle = resolver.resolve(pre, bodyStyle);
    CHECK_EQUAL(bodyStyle.inherited->tabSize, 8.0f);
    CHECK_EQUAL(preStyle.inherited->tabSize, 4.0f);
    CHECK(preStyle.inherited->whiteSpaceCollapse == css::WhiteSpaceCollapse::preserve);
    CHECK_EQUAL(resolver.resolve(span, preStyle).inherited->tabSize, 4.0f);
    const StyleChain page({LocalName::body, LocalName::pre});
    CHECK_EQUAL(page.last().inherited->tabSize, 8.0f);
}
