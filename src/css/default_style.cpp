#include "css/default_style.h"

#include "dom/document.h"

#include <array>
#include <initializer_list>
#include <vector>

namespace css {

namespace {

using dom::LocalName;

using Table = std::array<std::vector<Declaration>, dom::knownLocalNameCount>;

Length em(float value) {
    return {.value = value, .unit = LengthUnit::em};
}

Length px(float value) {
    return {.value = value, .unit = LengthUnit::px};
}

// Each tag's list gets the rule's declarations after those of earlier rules: every rule here has one specificity
// (a type selector, or :heading alone among headings), so order of appearance decides
// (https://drafts.csswg.org/css-cascade-5/#cascade-order).
void add(Table& table, std::initializer_list<LocalName> tags, std::initializer_list<Declaration> declarations) {
    for (const LocalName tag : tags) {
        std::vector<Declaration>& list = table[static_cast<std::size_t>(tag)];
        list.insert(list.end(), declarations);
    }
}

// HTML's logical properties are written physical below, as for horizontal, left-to-right text (writing-mode and
// direction come later): margin-block is top and bottom, margin-inline left and right, -inline-start left.

void addHiddenAndPage(Table& table) {
    // https://html.spec.whatwg.org/multipage/rendering.html#hidden-elements. [hidden] waits for attribute selectors;
    // noscript shows, the page parsed with scripting off.
    add(table,
        {LocalName::area, LocalName::base, LocalName::basefont, LocalName::datalist, LocalName::head, LocalName::link,
         LocalName::meta, LocalName::noembed, LocalName::noframes, LocalName::param, LocalName::rp, LocalName::script,
         LocalName::style, LocalName::template_, LocalName::title},
        {{Property::display, Display::none}});
    // https://html.spec.whatwg.org/multipage/rendering.html#the-page
    add(table, {LocalName::html, LocalName::body}, {{Property::display, Display::block}});
    // The same section's table: body's margins from its attributes, else 8px; the attributes come with
    // presentational hints.
    add(table, {LocalName::body},
        {{Property::marginTop, px(8)},
         {Property::marginRight, px(8)},
         {Property::marginBottom, px(8)},
         {Property::marginLeft, px(8)}});
}

// https://html.spec.whatwg.org/multipage/rendering.html#flow-content-3. dialog, [popover] and slot wait for
// attribute selectors, positioning and display: contents; form's margin is quirks mode's.
void addFlowContent(Table& table) {
    add(table,
        {LocalName::address, LocalName::blockquote, LocalName::center, LocalName::dialog, LocalName::div,
         LocalName::figure, LocalName::figcaption, LocalName::footer, LocalName::form, LocalName::header, LocalName::hr,
         LocalName::legend, LocalName::listing, LocalName::main, LocalName::p, LocalName::plaintext, LocalName::pre,
         LocalName::search, LocalName::xmp},
        {{Property::display, Display::block}});
    // margin-block: 1em
    add(table,
        {LocalName::blockquote, LocalName::figure, LocalName::listing, LocalName::p, LocalName::plaintext,
         LocalName::pre, LocalName::xmp},
        {{Property::marginTop, em(1)}, {Property::marginBottom, em(1)}});
    // margin-inline: 40px
    add(table, {LocalName::blockquote, LocalName::figure},
        {{Property::marginLeft, px(40)}, {Property::marginRight, px(40)}});
    add(table, {LocalName::address}, {{Property::fontStyle, FontStyle::italic}});
    // white-space: pre
    add(table, {LocalName::listing, LocalName::plaintext, LocalName::pre, LocalName::xmp},
        {{Property::fontFamily, GenericFamily::monospace},
         {Property::whiteSpaceCollapse, WhiteSpaceCollapse::preserve},
         {Property::textWrapMode, TextWrapMode::nowrap}});
}

// https://html.spec.whatwg.org/multipage/rendering.html#phrasing-content-3. sub and sup's vertical-align, links'
// colours, text-decoration, ruby and br's newline come with those properties.
void addPhrasingContent(Table& table) {
    add(table, {LocalName::cite, LocalName::dfn, LocalName::em, LocalName::i, LocalName::var},
        {{Property::fontStyle, FontStyle::italic}});
    add(table, {LocalName::b, LocalName::strong}, {{Property::fontWeight, FontWeightKeyword::bolder}});
    add(table, {LocalName::code, LocalName::kbd, LocalName::samp, LocalName::tt},
        {{Property::fontFamily, GenericFamily::monospace}});
    add(table, {LocalName::big}, {{Property::fontSize, RelativeSize::larger}});
    add(table, {LocalName::small}, {{Property::fontSize, RelativeSize::smaller}});
    // sub, sup { line-height: normal; font-size: smaller } (line-height's initial value already).
    add(table, {LocalName::sub, LocalName::sup}, {{Property::fontSize, RelativeSize::smaller}});
    // nobr { white-space: nowrap }
    add(table, {LocalName::nobr}, {{Property::textWrapMode, TextWrapMode::nowrap}});
}

// https://html.spec.whatwg.org/multipage/rendering.html#sections-and-headings. :heading is h1 to h6 until the
// headingoffset attribute.
void addSectionsAndHeadings(Table& table) {
    const std::initializer_list<LocalName> headings = {LocalName::h1, LocalName::h2, LocalName::h3,
                                                       LocalName::h4, LocalName::h5, LocalName::h6};
    add(table, {LocalName::article, LocalName::aside, LocalName::hgroup, LocalName::nav, LocalName::section},
        {{Property::display, Display::block}});
    add(table, headings, {{Property::display, Display::block}});
    add(table, headings, {{Property::fontWeight, FontWeightKeyword::bold}});
    // :heading(n) { margin-block: m; font-size: s }
    const auto heading = [&table](LocalName tag, float margin, float size) {
        add(table, {tag},
            {{Property::marginTop, em(margin)}, {Property::marginBottom, em(margin)}, {Property::fontSize, em(size)}});
    };
    heading(LocalName::h1, 0.67f, 2.00f);
    heading(LocalName::h2, 0.83f, 1.50f);
    heading(LocalName::h3, 1.00f, 1.17f);
    heading(LocalName::h4, 1.33f, 1.00f);
    heading(LocalName::h5, 1.67f, 0.83f);
    heading(LocalName::h6, 2.33f, 0.67f);
}

// https://html.spec.whatwg.org/multipage/rendering.html#lists. Nested lists' margins and markers, counters and the
// type attribute wait for combinators and attribute selectors; li's text-align: match-parent for text-align.
void addLists(Table& table) {
    add(table,
        {LocalName::dir, LocalName::dd, LocalName::dl, LocalName::dt, LocalName::menu, LocalName::ol, LocalName::ul},
        {{Property::display, Display::block}});
    add(table, {LocalName::li}, {{Property::display, Display::listItem}});
    // margin-block: 1em
    add(table, {LocalName::dir, LocalName::dl, LocalName::menu, LocalName::ol, LocalName::ul},
        {{Property::marginTop, em(1)}, {Property::marginBottom, em(1)}});
    // margin-inline-start: 40px
    add(table, {LocalName::dd}, {{Property::marginLeft, px(40)}});
    // padding-inline-start: 40px
    add(table, {LocalName::dir, LocalName::menu, LocalName::ol, LocalName::ul}, {{Property::paddingLeft, px(40)}});
    add(table, {LocalName::ol}, {{Property::listStyleType, ListStyleType::decimal}});
    add(table, {LocalName::dir, LocalName::menu, LocalName::ul}, {{Property::listStyleType, ListStyleType::disc}});
}

// https://html.spec.whatwg.org/multipage/rendering.html#tables-2: the displays, th's weight and cells' padding.
// Borders, spacing, alignment and the attributes wait for table layout (phase 4).
void addTables(Table& table) {
    add(table, {LocalName::table}, {{Property::display, Display::table}});
    add(table, {LocalName::caption}, {{Property::display, Display::tableCaption}});
    add(table, {LocalName::colgroup}, {{Property::display, Display::tableColumnGroup}});
    add(table, {LocalName::col}, {{Property::display, Display::tableColumn}});
    add(table, {LocalName::thead}, {{Property::display, Display::tableHeaderGroup}});
    add(table, {LocalName::tbody}, {{Property::display, Display::tableRowGroup}});
    add(table, {LocalName::tfoot}, {{Property::display, Display::tableFooterGroup}});
    add(table, {LocalName::tr}, {{Property::display, Display::tableRow}});
    add(table, {LocalName::td, LocalName::th}, {{Property::display, Display::tableCell}});
    // padding: 1px
    add(table, {LocalName::td, LocalName::th},
        {{Property::paddingTop, px(1)},
         {Property::paddingRight, px(1)},
         {Property::paddingBottom, px(1)},
         {Property::paddingLeft, px(1)}});
    add(table, {LocalName::th}, {{Property::fontWeight, FontWeightKeyword::bold}});
}

// In the sections' order, which is the sheet's.
Table makeTable() {
    Table table;
    addHiddenAndPage(table);
    addFlowContent(table);
    addPhrasingContent(table);
    addSectionsAndHeadings(table);
    addLists(table);
    addTables(table);
    return table;
}

} // namespace

std::span<const Declaration> defaultDeclarations(const dom::Element& element) {
    // Made once a process, on first use, as Blink parses its sheet once a renderer.
    static const Table table = makeTable();
    const auto tag = static_cast<std::size_t>(element.localName());
    if (element.namespaceUri() != dom::Namespace::html || tag >= table.size()) {
        return {};
    }
    return table[tag];
}

std::span<const Declaration> viewSourceDeclarations(const dom::Element& element) {
    // One rule, pre { tab-size: 4 }, so matched here rather than kept in a table a tag.
    static const std::array<Declaration, 1> pre = {Declaration{Property::tabSize, Number{.value = 4}}};
    if (!element.nodeDocument().isViewSource() || !element.is(dom::Namespace::html, LocalName::pre)) {
        return {};
    }
    return pre;
}

} // namespace css
