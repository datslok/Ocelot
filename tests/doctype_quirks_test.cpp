#include "test.h"

#include "dom/document.h"
#include "html/doctype_quirks.h"
#include "html/tree_builder.h"

#include <optional>
#include <string>

// The document's mode from its DOCTYPE, as the "initial" insertion mode sets it: one case per kind of condition in
// https://html.spec.whatwg.org/multipage/parsing.html#the-initial-insertion-mode.

namespace {

using dom::DocumentMode;

html::Doctype doctype(std::optional<std::u16string> name, std::optional<std::u16string> publicIdentifier = {},
                      std::optional<std::u16string> systemIdentifier = {}) {
    return {.name = std::move(name),
            .publicIdentifier = std::move(publicIdentifier),
            .systemIdentifier = std::move(systemIdentifier)};
}

DocumentMode modeOfDocument(std::u16string_view text) {
    dom::Document document;
    html::parseDocument(text, document, false);
    return document.mode();
}

} // namespace

TEST(doctypeQuirksKeepsTheHtml5DoctypeInNoQuirks) {
    CHECK(html::documentModeFor(doctype(u"html")) == DocumentMode::noQuirks);
    CHECK(html::documentModeFor(doctype(u"html", std::nullopt, u"about:legacy-compat")) == DocumentMode::noQuirks);
}

TEST(doctypeQuirksSetsQuirksForForceQuirksAndOtherNames) {
    html::Doctype forced = doctype(u"html");
    forced.forceQuirks = true;
    CHECK(html::documentModeFor(forced) == DocumentMode::quirks);
    CHECK(html::documentModeFor(doctype(u"svg")) == DocumentMode::quirks);
    CHECK(html::documentModeFor(doctype(std::nullopt)) == DocumentMode::quirks);
}

// The three exact public identifiers and the one exact system identifier, in any ASCII case, but whole.
TEST(doctypeQuirksMatchesExactIdentifiers) {
    CHECK(html::documentModeFor(doctype(u"html", u"html")) == DocumentMode::quirks);
    CHECK(html::documentModeFor(doctype(u"html", u"-//W3O//DTD W3 HTML Strict 3.0//EN//")) == DocumentMode::quirks);
    CHECK(html::documentModeFor(doctype(u"html", u"HTML ")) == DocumentMode::noQuirks);
    CHECK(html::documentModeFor(
              doctype(u"html", std::nullopt, u"HTTP://www.ibm.com/data/dtd/v11/ibmxhtml1-transitional.dtd")) ==
          DocumentMode::quirks);
}

// The 55 prefixes: the first and the last, in another case and with text after them.
TEST(doctypeQuirksMatchesPrefixes) {
    CHECK(html::documentModeFor(doctype(u"html", u"+//SILMARIL//DTD HTML PRO V0R11 19970101//EN")) ==
          DocumentMode::quirks);
    CHECK(html::documentModeFor(doctype(u"html", u"-//WebTechs//DTD Mozilla HTML//x")) == DocumentMode::quirks);
    CHECK(html::documentModeFor(doctype(u"html", u"-//WebTechs//DTD Mozilla HTM")) == DocumentMode::noQuirks);
}

// HTML 4.01 Frameset and Transitional are quirks without a system identifier (or with an empty one) and limited
// quirks with one; XHTML 1.0's are limited quirks either way.
TEST(doctypeQuirksSplitsHtml401OnTheSystemIdentifier) {
    const std::u16string transitional = u"-//W3C//DTD HTML 4.01 Transitional//EN";
    CHECK(html::documentModeFor(doctype(u"html", transitional)) == DocumentMode::quirks);
    CHECK(html::documentModeFor(doctype(u"html", transitional, u"")) == DocumentMode::quirks);
    CHECK(html::documentModeFor(doctype(u"html", transitional, u"x")) == DocumentMode::limitedQuirks);
    CHECK(html::documentModeFor(doctype(u"html", u"-//W3C//DTD HTML 4.01 Frameset//EN", u"x")) ==
          DocumentMode::limitedQuirks);
    CHECK(html::documentModeFor(doctype(u"html", u"-//W3C//DTD XHTML 1.0 Transitional//EN")) ==
          DocumentMode::limitedQuirks);
    CHECK(html::documentModeFor(doctype(u"html", u"-//W3C//DTD XHTML 1.0 Frameset//EN", u"x")) ==
          DocumentMode::limitedQuirks);
}

// The tree builder sets the mode from the DOCTYPE, and quirks when there is none.
TEST(doctypeQuirksSetsTheDocumentsMode) {
    CHECK(modeOfDocument(u"<!DOCTYPE html><p>") == DocumentMode::noQuirks);
    CHECK(modeOfDocument(u"<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 3.2//EN\">") == DocumentMode::quirks);
    CHECK(modeOfDocument(u"<p>") == DocumentMode::quirks);
}
