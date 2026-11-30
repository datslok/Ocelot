#include "test.h"

#include "html/foreign_names.h"

#include <optional>

// The foreign content name tables: each finds its first and last rows and nothing else, only by the lowered name.

TEST(foreignNamesSvgTags) {
    CHECK(html::adjustedSvgTagName(u"altglyph") == std::optional(dom::LocalName::altGlyph));
    CHECK(html::adjustedSvgTagName(u"foreignobject") == std::optional(dom::LocalName::foreignObject));
    CHECK(html::adjustedSvgTagName(u"textpath") == std::optional(dom::LocalName::textPath));
    CHECK(!html::adjustedSvgTagName(u"svg").has_value());
    CHECK(!html::adjustedSvgTagName(u"textPath").has_value());
    CHECK(!html::adjustedSvgTagName(u"").has_value());
}

TEST(foreignNamesSvgAttributes) {
    CHECK(html::adjustedSvgAttributeName(u"attributename") == std::optional(dom::LocalName::attributeName));
    CHECK(html::adjustedSvgAttributeName(u"viewbox") == std::optional(dom::LocalName::viewBox));
    CHECK(html::adjustedSvgAttributeName(u"zoomandpan") == std::optional(dom::LocalName::zoomAndPan));
    CHECK(!html::adjustedSvgAttributeName(u"width").has_value());
    CHECK(!html::adjustedSvgAttributeName(u"zzz").has_value());
}

TEST(foreignNamesMathmlAttributes) {
    CHECK(html::adjustedMathmlAttributeName(u"definitionurl") == std::optional(dom::LocalName::definitionURL));
    CHECK(!html::adjustedMathmlAttributeName(u"viewbox").has_value());
}

TEST(foreignNamesForeignAttributes) {
    const std::optional<html::ForeignAttributeName> first = html::adjustedForeignAttributeName(u"xlink:actuate");
    REQUIRE(first.has_value());
    CHECK(first->prefix == std::optional(dom::LocalName::xlink));
    CHECK(first->localName == dom::LocalName::actuate);
    CHECK(first->namespaceUri == dom::Namespace::xlink);
    const std::optional<html::ForeignAttributeName> lang = html::adjustedForeignAttributeName(u"xml:lang");
    REQUIRE(lang.has_value());
    CHECK(lang->prefix == std::optional(dom::LocalName::xml));
    CHECK(lang->namespaceUri == dom::Namespace::xml);
    const std::optional<html::ForeignAttributeName> xmlns = html::adjustedForeignAttributeName(u"xmlns");
    REQUIRE(xmlns.has_value());
    CHECK(!xmlns->prefix.has_value());
    CHECK(xmlns->localName == dom::LocalName::xmlns);
    CHECK(xmlns->namespaceUri == dom::Namespace::xmlns);
    const std::optional<html::ForeignAttributeName> last = html::adjustedForeignAttributeName(u"xmlns:xlink");
    REQUIRE(last.has_value());
    CHECK(last->prefix == std::optional(dom::LocalName::xmlns));
    CHECK(last->localName == dom::LocalName::xlink);
    CHECK(!html::adjustedForeignAttributeName(u"xlink:other").has_value());
    CHECK(!html::adjustedForeignAttributeName(u"href").has_value());
}
