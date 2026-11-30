#include "html/doctype_quirks.h"

#include "base/ascii.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace html {

namespace {

constexpr std::array<std::u16string_view, 3> quirksPublicIdentifiers = {
    u"-//W3O//DTD W3 HTML Strict 3.0//EN//",
    u"-/W3C/DTD HTML 4.0 Transitional/EN",
    u"HTML",
};

constexpr std::u16string_view quirksSystemIdentifier = u"http://www.ibm.com/data/dtd/v11/ibmxhtml1-transitional.dtd";

// "The public identifier starts with" one of these: the spec's 55, in its order.
constexpr std::array<std::u16string_view, 55> quirksPublicPrefixes = {
    u"+//Silmaril//dtd html Pro v0r11 19970101//",
    u"-//AS//DTD HTML 3.0 asWedit + extensions//",
    u"-//AdvaSoft Ltd//DTD HTML 3.0 asWedit + extensions//",
    u"-//IETF//DTD HTML 2.0 Level 1//",
    u"-//IETF//DTD HTML 2.0 Level 2//",
    u"-//IETF//DTD HTML 2.0 Strict Level 1//",
    u"-//IETF//DTD HTML 2.0 Strict Level 2//",
    u"-//IETF//DTD HTML 2.0 Strict//",
    u"-//IETF//DTD HTML 2.0//",
    u"-//IETF//DTD HTML 2.1E//",
    u"-//IETF//DTD HTML 3.0//",
    u"-//IETF//DTD HTML 3.2 Final//",
    u"-//IETF//DTD HTML 3.2//",
    u"-//IETF//DTD HTML 3//",
    u"-//IETF//DTD HTML Level 0//",
    u"-//IETF//DTD HTML Level 1//",
    u"-//IETF//DTD HTML Level 2//",
    u"-//IETF//DTD HTML Level 3//",
    u"-//IETF//DTD HTML Strict Level 0//",
    u"-//IETF//DTD HTML Strict Level 1//",
    u"-//IETF//DTD HTML Strict Level 2//",
    u"-//IETF//DTD HTML Strict Level 3//",
    u"-//IETF//DTD HTML Strict//",
    u"-//IETF//DTD HTML//",
    u"-//Metrius//DTD Metrius Presentational//",
    u"-//Microsoft//DTD Internet Explorer 2.0 HTML Strict//",
    u"-//Microsoft//DTD Internet Explorer 2.0 HTML//",
    u"-//Microsoft//DTD Internet Explorer 2.0 Tables//",
    u"-//Microsoft//DTD Internet Explorer 3.0 HTML Strict//",
    u"-//Microsoft//DTD Internet Explorer 3.0 HTML//",
    u"-//Microsoft//DTD Internet Explorer 3.0 Tables//",
    u"-//Netscape Comm. Corp.//DTD HTML//",
    u"-//Netscape Comm. Corp.//DTD Strict HTML//",
    u"-//O'Reilly and Associates//DTD HTML 2.0//",
    u"-//O'Reilly and Associates//DTD HTML Extended 1.0//",
    u"-//O'Reilly and Associates//DTD HTML Extended Relaxed 1.0//",
    u"-//SQ//DTD HTML 2.0 HoTMetaL + extensions//",
    u"-//SoftQuad Software//DTD HoTMetaL PRO 6.0::19990601::extensions to HTML 4.0//",
    u"-//SoftQuad//DTD HoTMetaL PRO 4.0::19971010::extensions to HTML 4.0//",
    u"-//Spyglass//DTD HTML 2.0 Extended//",
    u"-//Sun Microsystems Corp.//DTD HotJava HTML//",
    u"-//Sun Microsystems Corp.//DTD HotJava Strict HTML//",
    u"-//W3C//DTD HTML 3 1995-03-24//",
    u"-//W3C//DTD HTML 3.2 Draft//",
    u"-//W3C//DTD HTML 3.2 Final//",
    u"-//W3C//DTD HTML 3.2//",
    u"-//W3C//DTD HTML 3.2S Draft//",
    u"-//W3C//DTD HTML 4.0 Frameset//",
    u"-//W3C//DTD HTML 4.0 Transitional//",
    u"-//W3C//DTD HTML Experimental 19960712//",
    u"-//W3C//DTD HTML Experimental 970421//",
    u"-//W3C//DTD W3 HTML//",
    u"-//W3O//DTD W3 HTML 3.0//",
    u"-//WebTechs//DTD Mozilla HTML 2.0//",
    u"-//WebTechs//DTD Mozilla HTML//",
};

// Quirks without a system identifier (missing or empty), limited quirks with one.
constexpr std::array<std::u16string_view, 2> html401Prefixes = {
    u"-//W3C//DTD HTML 4.01 Frameset//",
    u"-//W3C//DTD HTML 4.01 Transitional//",
};

constexpr std::array<std::u16string_view, 2> limitedQuirksPublicPrefixes = {
    u"-//W3C//DTD XHTML 1.0 Frameset//",
    u"-//W3C//DTD XHTML 1.0 Transitional//",
};

bool startsWithIgnoringAsciiCase(std::u16string_view text, std::u16string_view prefix) {
    return text.size() >= prefix.size() && base::equalsIgnoringAsciiCase(text.substr(0, prefix.size()), prefix);
}

template <std::size_t count>
bool equalsOne(std::u16string_view text, const std::array<std::u16string_view, count>& words) {
    return std::ranges::any_of(words,
                               [&](std::u16string_view word) { return base::equalsIgnoringAsciiCase(text, word); });
}

template <std::size_t count>
bool startsWithOne(std::u16string_view text, const std::array<std::u16string_view, count>& prefixes) {
    return std::ranges::any_of(prefixes,
                               [&](std::u16string_view prefix) { return startsWithIgnoringAsciiCase(text, prefix); });
}

bool isQuirks(const Doctype& doctype) {
    if (doctype.forceQuirks || doctype.name != u"html") {
        return true;
    }
    if (doctype.systemIdentifier && base::equalsIgnoringAsciiCase(*doctype.systemIdentifier, quirksSystemIdentifier)) {
        return true;
    }
    // Every other condition is on the public identifier, which a missing one never meets.
    if (!doctype.publicIdentifier) {
        return false;
    }
    const std::u16string_view publicIdentifier = *doctype.publicIdentifier;
    const bool noSystemIdentifier = !doctype.systemIdentifier || doctype.systemIdentifier->empty();
    return equalsOne(publicIdentifier, quirksPublicIdentifiers) ||
           startsWithOne(publicIdentifier, quirksPublicPrefixes) ||
           (noSystemIdentifier && startsWithOne(publicIdentifier, html401Prefixes));
}

// Asked only once the quirks conditions failed, so a 4.01 identifier here has a system identifier.
bool isLimitedQuirks(const Doctype& doctype) {
    if (!doctype.publicIdentifier) {
        return false;
    }
    return startsWithOne(*doctype.publicIdentifier, limitedQuirksPublicPrefixes) ||
           startsWithOne(*doctype.publicIdentifier, html401Prefixes);
}

} // namespace

dom::DocumentMode documentModeFor(const Doctype& doctype) {
    if (isQuirks(doctype)) {
        return dom::DocumentMode::quirks;
    }
    if (isLimitedQuirks(doctype)) {
        return dom::DocumentMode::limitedQuirks;
    }
    return dom::DocumentMode::noQuirks;
}

} // namespace html
