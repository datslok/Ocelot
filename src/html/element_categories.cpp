#include "html/element_categories.h"

#include "base/ascii.h"

namespace html {

namespace {

using dom::LocalName;

bool isSpecialHtml(LocalName localName) {
    switch (localName) {
    case LocalName::address:
    case LocalName::applet:
    case LocalName::area:
    case LocalName::article:
    case LocalName::aside:
    case LocalName::base:
    case LocalName::basefont:
    case LocalName::bgsound:
    case LocalName::blockquote:
    case LocalName::body:
    case LocalName::br:
    case LocalName::button:
    case LocalName::caption:
    case LocalName::center:
    case LocalName::col:
    case LocalName::colgroup:
    case LocalName::dd:
    case LocalName::details:
    case LocalName::dir:
    case LocalName::div:
    case LocalName::dl:
    case LocalName::dt:
    case LocalName::embed:
    case LocalName::fieldset:
    case LocalName::figcaption:
    case LocalName::figure:
    case LocalName::footer:
    case LocalName::form:
    case LocalName::frame:
    case LocalName::frameset:
    case LocalName::h1:
    case LocalName::h2:
    case LocalName::h3:
    case LocalName::h4:
    case LocalName::h5:
    case LocalName::h6:
    case LocalName::head:
    case LocalName::header:
    case LocalName::hgroup:
    case LocalName::hr:
    case LocalName::html:
    case LocalName::iframe:
    case LocalName::img:
    case LocalName::input:
    case LocalName::keygen:
    case LocalName::li:
    case LocalName::link:
    case LocalName::listing:
    case LocalName::main:
    case LocalName::marquee:
    case LocalName::menu:
    case LocalName::meta:
    case LocalName::nav:
    case LocalName::noembed:
    case LocalName::noframes:
    case LocalName::noscript:
    case LocalName::object:
    case LocalName::ol:
    case LocalName::p:
    case LocalName::param:
    case LocalName::plaintext:
    case LocalName::pre:
    case LocalName::script:
    case LocalName::search:
    case LocalName::section:
    case LocalName::select:
    case LocalName::source:
    case LocalName::style:
    case LocalName::summary:
    case LocalName::table:
    case LocalName::tbody:
    case LocalName::td:
    case LocalName::template_:
    case LocalName::textarea:
    case LocalName::tfoot:
    case LocalName::th:
    case LocalName::thead:
    case LocalName::title:
    case LocalName::tr:
    case LocalName::track:
    case LocalName::ul:
    case LocalName::wbr:
    case LocalName::xmp:
        return true;
    default:
        return false;
    }
}

bool impliedEndTagName(LocalName localName) {
    switch (localName) {
    case LocalName::dd:
    case LocalName::dt:
    case LocalName::li:
    case LocalName::optgroup:
    case LocalName::option:
    case LocalName::p:
    case LocalName::rb:
    case LocalName::rp:
    case LocalName::rt:
    case LocalName::rtc:
        return true;
    default:
        return false;
    }
}

} // namespace

bool isSpecial(const dom::Element& element) {
    const LocalName localName = element.localName();
    switch (element.namespaceUri()) {
    case dom::Namespace::html:
        return isSpecialHtml(localName);
    case dom::Namespace::mathml:
        return localName == LocalName::mi || localName == LocalName::mo || localName == LocalName::mn ||
               localName == LocalName::ms || localName == LocalName::mtext || localName == LocalName::annotationXml;
    case dom::Namespace::svg:
        return localName == LocalName::foreignObject || localName == LocalName::desc || localName == LocalName::title;
    default:
        return false;
    }
}

bool hasImpliedEndTag(const dom::Element& element) {
    return element.namespaceUri() == dom::Namespace::html && impliedEndTagName(element.localName());
}

bool hasImpliedEndTagThoroughly(const dom::Element& element) {
    if (element.namespaceUri() != dom::Namespace::html) {
        return false;
    }
    switch (element.localName()) {
    case LocalName::caption:
    case LocalName::colgroup:
    case LocalName::tbody:
    case LocalName::td:
    case LocalName::tfoot:
    case LocalName::th:
    case LocalName::thead:
    case LocalName::tr:
        return true;
    default:
        return impliedEndTagName(element.localName());
    }
}

bool causesFosterParenting(const dom::Element& element) {
    if (element.namespaceUri() != dom::Namespace::html) {
        return false;
    }
    const LocalName localName = element.localName();
    return localName == LocalName::table || localName == LocalName::tbody || localName == LocalName::tfoot ||
           localName == LocalName::thead || localName == LocalName::tr;
}

bool isHeadingName(LocalName localName) {
    return localName == LocalName::h1 || localName == LocalName::h2 || localName == LocalName::h3 ||
           localName == LocalName::h4 || localName == LocalName::h5 || localName == LocalName::h6;
}

bool isMathmlTextIntegrationPoint(const dom::Element& element) {
    if (element.namespaceUri() != dom::Namespace::mathml) {
        return false;
    }
    const LocalName localName = element.localName();
    return localName == LocalName::mi || localName == LocalName::mo || localName == LocalName::mn ||
           localName == LocalName::ms || localName == LocalName::mtext;
}

bool isHtmlIntegrationPoint(const dom::Element& element) {
    if (element.is(dom::Namespace::mathml, LocalName::annotationXml)) {
        const dom::Attribute* encoding = element.findAttribute(dom::Namespace::none, LocalName::encoding);
        return encoding != nullptr && (base::equalsIgnoringAsciiCase(encoding->value, u"text/html") ||
                                       base::equalsIgnoringAsciiCase(encoding->value, u"application/xhtml+xml"));
    }
    return element.is(dom::Namespace::svg, LocalName::foreignObject) ||
           element.is(dom::Namespace::svg, LocalName::desc) || element.is(dom::Namespace::svg, LocalName::title);
}

bool isForeignBreakoutStartTag(LocalName localName, bool fontHasColorFaceOrSize) {
    switch (localName) {
    case LocalName::b:
    case LocalName::big:
    case LocalName::blockquote:
    case LocalName::body:
    case LocalName::br:
    case LocalName::center:
    case LocalName::code:
    case LocalName::dd:
    case LocalName::div:
    case LocalName::dl:
    case LocalName::dt:
    case LocalName::em:
    case LocalName::embed:
    case LocalName::h1:
    case LocalName::h2:
    case LocalName::h3:
    case LocalName::h4:
    case LocalName::h5:
    case LocalName::h6:
    case LocalName::head:
    case LocalName::hr:
    case LocalName::i:
    case LocalName::img:
    case LocalName::li:
    case LocalName::listing:
    case LocalName::menu:
    case LocalName::meta:
    case LocalName::nobr:
    case LocalName::ol:
    case LocalName::p:
    case LocalName::pre:
    case LocalName::ruby:
    case LocalName::s:
    case LocalName::small:
    case LocalName::span:
    case LocalName::strong:
    case LocalName::strike:
    case LocalName::sub:
    case LocalName::sup:
    case LocalName::table:
    case LocalName::tt:
    case LocalName::u:
    case LocalName::ul:
    case LocalName::var:
        return true;
    case LocalName::font:
        return fontHasColorFaceOrSize;
    default:
        return false;
    }
}

State contentStateFor(LocalName localName, bool scripting) {
    switch (localName) {
    case LocalName::title:
    case LocalName::textarea:
        return State::rcdata;
    case LocalName::style:
    case LocalName::xmp:
    case LocalName::iframe:
    case LocalName::noembed:
    case LocalName::noframes:
        return State::rawtext;
    case LocalName::script:
        return State::scriptData;
    case LocalName::noscript:
        return scripting ? State::rawtext : State::data;
    case LocalName::plaintext:
        return State::plaintext;
    default:
        return State::data;
    }
}

} // namespace html
