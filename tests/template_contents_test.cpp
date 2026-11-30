#include "test.h"

#include "dom/document.h"

// https://html.spec.whatwg.org/multipage/scripting.html#template-contents: each HTML template gets a fragment for its
// contents when created, owned by an inert document that the page's document makes once and shares its names with.

namespace {

dom::Element& htmlTemplate(dom::Document& document) {
    return document.createElement(dom::Namespace::html, dom::LocalName::template_);
}

} // namespace

TEST(templateContentsAreAFragmentHostedByTheTemplate) {
    dom::Document document;
    dom::Element& element = htmlTemplate(document);
    dom::DocumentFragment* contents = document.templateContents(element);
    REQUIRE(contents != nullptr);
    CHECK(contents->host() == &element);
    CHECK(contents->firstChild() == nullptr);
    CHECK(document.templateContents(element) == contents);
}

TEST(templateContentsOnlyForAnHtmlTemplate) {
    dom::Document document;
    CHECK(document.templateContents(document.createElement(dom::Namespace::html, dom::LocalName::div)) == nullptr);
    CHECK(document.templateContents(document.createElement(dom::Namespace::svg, dom::LocalName::template_)) == nullptr);
    CHECK(document.createDocumentFragment().host() == nullptr);
}

// https://html.spec.whatwg.org/multipage/scripting.html#appropriate-template-contents-owner-document
TEST(templateContentsLiveInOneInertDocument) {
    dom::Document document;
    // Taken before the second template, so a second inert document replacing the first shows as a new address.
    dom::Document& inert = document.templateContents(htmlTemplate(document))->nodeDocument();
    CHECK(&inert != &document);
    CHECK(&document.templateContents(htmlTemplate(document))->nodeDocument() == &inert);
    // A template inside the contents is made by the inert document, which is its own owner.
    dom::Element& nested = htmlTemplate(inert);
    CHECK(&inert.templateContents(nested)->nodeDocument() == &inert);
}

// The tree builder interns a tag's name in the page's document and creates the element in the inert one, so the two
// share one table: an id means the same name in both.
TEST(templateContentsShareTheDocumentsNames) {
    dom::Document document;
    dom::Document& inert = document.templateContents(htmlTemplate(document))->nodeDocument();
    const dom::LocalName madeUp = document.localNames().intern(u"made-up");
    CHECK(inert.localNames().text(madeUp) == u"made-up");
    CHECK(&inert.localNames() == &document.localNames());
}
