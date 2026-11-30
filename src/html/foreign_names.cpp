#include "html/foreign_names.h"

#include <algorithm>
#include <array>

namespace html {

namespace {

using dom::LocalName;
using dom::Namespace;

struct NameFix {
    std::u16string_view lowered;
    LocalName name;
};

struct ForeignAttributeFix {
    std::u16string_view qualified;
    std::optional<LocalName> prefix;
    LocalName localName;
    Namespace namespaceUri;
};

// The spec's 37 rows, in its order, which is sorted.
constexpr std::array svgTagNames{
    NameFix{.lowered = u"altglyph", .name = LocalName::altGlyph},
    NameFix{.lowered = u"altglyphdef", .name = LocalName::altGlyphDef},
    NameFix{.lowered = u"altglyphitem", .name = LocalName::altGlyphItem},
    NameFix{.lowered = u"animatecolor", .name = LocalName::animateColor},
    NameFix{.lowered = u"animatemotion", .name = LocalName::animateMotion},
    NameFix{.lowered = u"animatetransform", .name = LocalName::animateTransform},
    NameFix{.lowered = u"clippath", .name = LocalName::clipPath},
    NameFix{.lowered = u"feblend", .name = LocalName::feBlend},
    NameFix{.lowered = u"fecolormatrix", .name = LocalName::feColorMatrix},
    NameFix{.lowered = u"fecomponenttransfer", .name = LocalName::feComponentTransfer},
    NameFix{.lowered = u"fecomposite", .name = LocalName::feComposite},
    NameFix{.lowered = u"feconvolvematrix", .name = LocalName::feConvolveMatrix},
    NameFix{.lowered = u"fediffuselighting", .name = LocalName::feDiffuseLighting},
    NameFix{.lowered = u"fedisplacementmap", .name = LocalName::feDisplacementMap},
    NameFix{.lowered = u"fedistantlight", .name = LocalName::feDistantLight},
    NameFix{.lowered = u"fedropshadow", .name = LocalName::feDropShadow},
    NameFix{.lowered = u"feflood", .name = LocalName::feFlood},
    NameFix{.lowered = u"fefunca", .name = LocalName::feFuncA},
    NameFix{.lowered = u"fefuncb", .name = LocalName::feFuncB},
    NameFix{.lowered = u"fefuncg", .name = LocalName::feFuncG},
    NameFix{.lowered = u"fefuncr", .name = LocalName::feFuncR},
    NameFix{.lowered = u"fegaussianblur", .name = LocalName::feGaussianBlur},
    NameFix{.lowered = u"feimage", .name = LocalName::feImage},
    NameFix{.lowered = u"femerge", .name = LocalName::feMerge},
    NameFix{.lowered = u"femergenode", .name = LocalName::feMergeNode},
    NameFix{.lowered = u"femorphology", .name = LocalName::feMorphology},
    NameFix{.lowered = u"feoffset", .name = LocalName::feOffset},
    NameFix{.lowered = u"fepointlight", .name = LocalName::fePointLight},
    NameFix{.lowered = u"fespecularlighting", .name = LocalName::feSpecularLighting},
    NameFix{.lowered = u"fespotlight", .name = LocalName::feSpotLight},
    NameFix{.lowered = u"fetile", .name = LocalName::feTile},
    NameFix{.lowered = u"feturbulence", .name = LocalName::feTurbulence},
    NameFix{.lowered = u"foreignobject", .name = LocalName::foreignObject},
    NameFix{.lowered = u"glyphref", .name = LocalName::glyphRef},
    NameFix{.lowered = u"lineargradient", .name = LocalName::linearGradient},
    NameFix{.lowered = u"radialgradient", .name = LocalName::radialGradient},
    NameFix{.lowered = u"textpath", .name = LocalName::textPath},
};

// The spec's 58 rows, in its order, which is sorted.
constexpr std::array svgAttributeNames{
    NameFix{.lowered = u"attributename", .name = LocalName::attributeName},
    NameFix{.lowered = u"attributetype", .name = LocalName::attributeType},
    NameFix{.lowered = u"basefrequency", .name = LocalName::baseFrequency},
    NameFix{.lowered = u"baseprofile", .name = LocalName::baseProfile},
    NameFix{.lowered = u"calcmode", .name = LocalName::calcMode},
    NameFix{.lowered = u"clippathunits", .name = LocalName::clipPathUnits},
    NameFix{.lowered = u"diffuseconstant", .name = LocalName::diffuseConstant},
    NameFix{.lowered = u"edgemode", .name = LocalName::edgeMode},
    NameFix{.lowered = u"filterunits", .name = LocalName::filterUnits},
    NameFix{.lowered = u"glyphref", .name = LocalName::glyphRef},
    NameFix{.lowered = u"gradienttransform", .name = LocalName::gradientTransform},
    NameFix{.lowered = u"gradientunits", .name = LocalName::gradientUnits},
    NameFix{.lowered = u"kernelmatrix", .name = LocalName::kernelMatrix},
    NameFix{.lowered = u"kernelunitlength", .name = LocalName::kernelUnitLength},
    NameFix{.lowered = u"keypoints", .name = LocalName::keyPoints},
    NameFix{.lowered = u"keysplines", .name = LocalName::keySplines},
    NameFix{.lowered = u"keytimes", .name = LocalName::keyTimes},
    NameFix{.lowered = u"lengthadjust", .name = LocalName::lengthAdjust},
    NameFix{.lowered = u"limitingconeangle", .name = LocalName::limitingConeAngle},
    NameFix{.lowered = u"markerheight", .name = LocalName::markerHeight},
    NameFix{.lowered = u"markerunits", .name = LocalName::markerUnits},
    NameFix{.lowered = u"markerwidth", .name = LocalName::markerWidth},
    NameFix{.lowered = u"maskcontentunits", .name = LocalName::maskContentUnits},
    NameFix{.lowered = u"maskunits", .name = LocalName::maskUnits},
    NameFix{.lowered = u"numoctaves", .name = LocalName::numOctaves},
    NameFix{.lowered = u"pathlength", .name = LocalName::pathLength},
    NameFix{.lowered = u"patterncontentunits", .name = LocalName::patternContentUnits},
    NameFix{.lowered = u"patterntransform", .name = LocalName::patternTransform},
    NameFix{.lowered = u"patternunits", .name = LocalName::patternUnits},
    NameFix{.lowered = u"pointsatx", .name = LocalName::pointsAtX},
    NameFix{.lowered = u"pointsaty", .name = LocalName::pointsAtY},
    NameFix{.lowered = u"pointsatz", .name = LocalName::pointsAtZ},
    NameFix{.lowered = u"preservealpha", .name = LocalName::preserveAlpha},
    NameFix{.lowered = u"preserveaspectratio", .name = LocalName::preserveAspectRatio},
    NameFix{.lowered = u"primitiveunits", .name = LocalName::primitiveUnits},
    NameFix{.lowered = u"refx", .name = LocalName::refX},
    NameFix{.lowered = u"refy", .name = LocalName::refY},
    NameFix{.lowered = u"repeatcount", .name = LocalName::repeatCount},
    NameFix{.lowered = u"repeatdur", .name = LocalName::repeatDur},
    NameFix{.lowered = u"requiredextensions", .name = LocalName::requiredExtensions},
    NameFix{.lowered = u"requiredfeatures", .name = LocalName::requiredFeatures},
    NameFix{.lowered = u"specularconstant", .name = LocalName::specularConstant},
    NameFix{.lowered = u"specularexponent", .name = LocalName::specularExponent},
    NameFix{.lowered = u"spreadmethod", .name = LocalName::spreadMethod},
    NameFix{.lowered = u"startoffset", .name = LocalName::startOffset},
    NameFix{.lowered = u"stddeviation", .name = LocalName::stdDeviation},
    NameFix{.lowered = u"stitchtiles", .name = LocalName::stitchTiles},
    NameFix{.lowered = u"surfacescale", .name = LocalName::surfaceScale},
    NameFix{.lowered = u"systemlanguage", .name = LocalName::systemLanguage},
    NameFix{.lowered = u"tablevalues", .name = LocalName::tableValues},
    NameFix{.lowered = u"targetx", .name = LocalName::targetX},
    NameFix{.lowered = u"targety", .name = LocalName::targetY},
    NameFix{.lowered = u"textlength", .name = LocalName::textLength},
    NameFix{.lowered = u"viewbox", .name = LocalName::viewBox},
    NameFix{.lowered = u"viewtarget", .name = LocalName::viewTarget},
    NameFix{.lowered = u"xchannelselector", .name = LocalName::xChannelSelector},
    NameFix{.lowered = u"ychannelselector", .name = LocalName::yChannelSelector},
    NameFix{.lowered = u"zoomandpan", .name = LocalName::zoomAndPan},
};

// The spec's 11 rows, in its order, which is sorted.
constexpr std::array foreignAttributeNames{
    ForeignAttributeFix{.qualified = u"xlink:actuate",
                        .prefix = LocalName::xlink,
                        .localName = LocalName::actuate,
                        .namespaceUri = Namespace::xlink},
    ForeignAttributeFix{.qualified = u"xlink:arcrole",
                        .prefix = LocalName::xlink,
                        .localName = LocalName::arcrole,
                        .namespaceUri = Namespace::xlink},
    ForeignAttributeFix{.qualified = u"xlink:href",
                        .prefix = LocalName::xlink,
                        .localName = LocalName::href,
                        .namespaceUri = Namespace::xlink},
    ForeignAttributeFix{.qualified = u"xlink:role",
                        .prefix = LocalName::xlink,
                        .localName = LocalName::role,
                        .namespaceUri = Namespace::xlink},
    ForeignAttributeFix{.qualified = u"xlink:show",
                        .prefix = LocalName::xlink,
                        .localName = LocalName::show,
                        .namespaceUri = Namespace::xlink},
    ForeignAttributeFix{.qualified = u"xlink:title",
                        .prefix = LocalName::xlink,
                        .localName = LocalName::title,
                        .namespaceUri = Namespace::xlink},
    ForeignAttributeFix{.qualified = u"xlink:type",
                        .prefix = LocalName::xlink,
                        .localName = LocalName::type,
                        .namespaceUri = Namespace::xlink},
    ForeignAttributeFix{.qualified = u"xml:lang",
                        .prefix = LocalName::xml,
                        .localName = LocalName::lang,
                        .namespaceUri = Namespace::xml},
    ForeignAttributeFix{.qualified = u"xml:space",
                        .prefix = LocalName::xml,
                        .localName = LocalName::space,
                        .namespaceUri = Namespace::xml},
    ForeignAttributeFix{
        .qualified = u"xmlns", .prefix = std::nullopt, .localName = LocalName::xmlns, .namespaceUri = Namespace::xmlns},
    ForeignAttributeFix{.qualified = u"xmlns:xlink",
                        .prefix = LocalName::xmlns,
                        .localName = LocalName::xlink,
                        .namespaceUri = Namespace::xmlns},
};

static_assert(std::ranges::is_sorted(svgTagNames, {}, &NameFix::lowered));
static_assert(std::ranges::is_sorted(svgAttributeNames, {}, &NameFix::lowered));
static_assert(std::ranges::is_sorted(foreignAttributeNames, {}, &ForeignAttributeFix::qualified));

template <typename Table>
auto find(const Table& table, std::u16string_view text, std::u16string_view std::ranges::range_value_t<Table>::* key)
    -> const std::ranges::range_value_t<Table>* {
    const auto found = std::ranges::lower_bound(table, text, {}, key);
    return found != table.end() && (*found).*key == text ? &*found : nullptr;
}

} // namespace

std::optional<LocalName> adjustedSvgTagName(std::u16string_view loweredName) {
    const NameFix* fix = find(svgTagNames, loweredName, &NameFix::lowered);
    return fix != nullptr ? std::optional(fix->name) : std::nullopt;
}

std::optional<LocalName> adjustedSvgAttributeName(std::u16string_view loweredName) {
    const NameFix* fix = find(svgAttributeNames, loweredName, &NameFix::lowered);
    return fix != nullptr ? std::optional(fix->name) : std::nullopt;
}

std::optional<LocalName> adjustedMathmlAttributeName(std::u16string_view loweredName) {
    // The spec's one name, not a table.
    return loweredName == u"definitionurl" ? std::optional(LocalName::definitionURL) : std::nullopt;
}

std::optional<ForeignAttributeName> adjustedForeignAttributeName(std::u16string_view qualifiedName) {
    const ForeignAttributeFix* fix = find(foreignAttributeNames, qualifiedName, &ForeignAttributeFix::qualified);
    if (fix == nullptr) {
        return std::nullopt;
    }
    return ForeignAttributeName{.prefix = fix->prefix, .localName = fix->localName, .namespaceUri = fix->namespaceUri};
}

} // namespace html
