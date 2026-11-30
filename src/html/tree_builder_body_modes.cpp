#include "html/tree_builder.h"

#include "base/ascii.h"
#include "html/element_categories.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

// The "in body", "text", "after body" and "after after body" insertion modes
// (https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inbody and the rest), each entry in the spec's
// order. Parse errors are not reported yet, as in tree_builder_head_modes.cpp. The entries that need what later
// substeps of ROADMAP.md's tree builder bring are handled as "any other" tag until then: math and svg (6). The
// adoption agency is in tree_builder_adoption_agency.cpp.

namespace html {

namespace {

using dom::LocalName;

bool isWhitespace(char16_t character) {
    return base::isAsciiWhitespace(char32_t{character});
}

} // namespace

// A frameset replaces the body while nothing has made the page a body's (frameset-ok): the body leaves the tree and
// everything open in it is closed. A template on the stack clears frameset-ok, so its contents never get here.
void TreeBuilder::inBodyFrameset(const Token& token) {
    // The fragment case.
    if (openElements.size() == 1 || !isHtml(openElements.at(1), LocalName::body)) {
        return;
    }
    if (!framesetOk) {
        return;
    }
    // Steps 1 to 4.
    dom::Element& body = openElements.at(1);
    if (body.parent() != nullptr) {
        dom::remove(body);
    }
    while (openElements.size() > 1) {
        openElements.pop();
    }
    insertHtmlElement(tagName, token.attributes);
    insertionMode = InsertionMode::inFrameset;
}

bool TreeBuilder::isHiddenInput(const Token& token) {
    return std::ranges::any_of(token.attributes, [](const Attribute& attribute) {
        return attribute.name == u"type" && base::equalsIgnoringAsciiCase(attribute.value, u"hidden");
    });
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inbody
void TreeBuilder::inBody(const Token& token) {
    switch (token.type) {
    case TokenType::comment:
        return insertComment(token);
    case TokenType::processingInstruction:
        return insertProcessingInstruction(token);
    case TokenType::doctype:
        return;
    case TokenType::startTag:
        return inBodyStartTag(token);
    case TokenType::endTag:
        return inBodyEndTag(token);
    case TokenType::endOfFile:
        // The open elements that make it a parse error are not reported yet.
        if (!templateInsertionModes.empty()) {
            return inTemplate(token);
        }
        return stopParsing();
    case TokenType::character:
        return inBodyCharacters(token.data);
    }
}

// The three character entries for a run at once: NULs are dropped; the rest is inserted after reconstructing the
// active formatting elements, and anything but whitespace sets frameset-ok to "not ok".
void TreeBuilder::inBodyCharacters(std::u16string_view characters) {
    std::u16string withoutNulls;
    if (characters.contains(u'\0')) {
        std::ranges::copy_if(characters, std::back_inserter(withoutNulls), [](char16_t unit) { return unit != u'\0'; });
        characters = withoutNulls;
    }
    if (characters.empty()) {
        return;
    }
    reconstructActiveFormattingElements();
    insertCharacters(characters);
    if (!std::ranges::all_of(characters, isWhitespace)) {
        framesetOk = false;
    }
}

void TreeBuilder::inBodyStartTag(const Token& token) {
    switch (tagName) {
    case LocalName::html:
        if (!openElements.containsHtml(LocalName::template_)) {
            appendMissingAttributes(openElements.at(0), token.attributes);
        }
        return;
    case LocalName::base:
    case LocalName::basefont:
    case LocalName::bgsound:
    case LocalName::link:
    case LocalName::meta:
    case LocalName::noframes:
    case LocalName::script:
    case LocalName::style:
    case LocalName::template_:
    case LocalName::title:
        return inHead(token);
    case LocalName::body:
        if (openElements.size() == 1 || !isHtml(openElements.at(1), LocalName::body) ||
            openElements.containsHtml(LocalName::template_)) {
            return;
        }
        framesetOk = false;
        appendMissingAttributes(openElements.at(1), token.attributes);
        return;
    case LocalName::frameset:
        return inBodyFrameset(token);
    case LocalName::address:
    case LocalName::article:
    case LocalName::aside:
    case LocalName::blockquote:
    case LocalName::center:
    case LocalName::details:
    case LocalName::dialog:
    case LocalName::dir:
    case LocalName::div:
    case LocalName::dl:
    case LocalName::fieldset:
    case LocalName::figcaption:
    case LocalName::figure:
    case LocalName::footer:
    case LocalName::header:
    case LocalName::hgroup:
    case LocalName::main:
    case LocalName::menu:
    case LocalName::nav:
    case LocalName::ol:
    case LocalName::p:
    case LocalName::search:
    case LocalName::section:
    case LocalName::summary:
    case LocalName::ul:
        closePElementInButtonScope();
        insertHtmlElement(tagName, token.attributes);
        return;
    case LocalName::h1:
    case LocalName::h2:
    case LocalName::h3:
    case LocalName::h4:
    case LocalName::h5:
    case LocalName::h6:
        closePElementInButtonScope();
        if (openElements.currentNode().namespaceUri() == dom::Namespace::html &&
            isHeadingName(openElements.currentNode().localName())) {
            openElements.pop();
        }
        insertHtmlElement(tagName, token.attributes);
        return;
    case LocalName::pre:
    case LocalName::listing:
        closePElementInButtonScope();
        insertHtmlElement(tagName, token.attributes);
        skipNextNewline = true;
        framesetOk = false;
        return;
    case LocalName::form:
        if (formElement != nullptr && !parsingTemplateContents()) {
            return;
        }
        closePElementInButtonScope();
        {
            dom::Element& element = insertHtmlElement(tagName, token.attributes);
            if (!parsingTemplateContents()) {
                formElement = &element;
            }
        }
        return;
    case LocalName::li:
    case LocalName::dd:
    case LocalName::dt:
        return inBodyListItem(token);
    case LocalName::plaintext:
        closePElementInButtonScope();
        insertHtmlElement(tagName, token.attributes);
        tokenizer.switchTo(State::plaintext);
        return;
    case LocalName::button:
        // Steps 1 to 4.
        if (openElements.hasInScope(LocalName::button, Scope::normal)) {
            generateImpliedEndTags();
            openElements.popUntil(LocalName::button);
        }
        reconstructActiveFormattingElements();
        insertHtmlElement(tagName, token.attributes);
        framesetOk = false;
        return;
    case LocalName::a:
        return inBodyAnchor(token);
    case LocalName::b:
    case LocalName::big:
    case LocalName::code:
    case LocalName::em:
    case LocalName::font:
    case LocalName::i:
    case LocalName::s:
    case LocalName::small:
    case LocalName::strike:
    case LocalName::strong:
    case LocalName::tt:
    case LocalName::u:
        return inBodyFormattingElement(token);
    case LocalName::nobr:
        return inBodyNobr(token);
    case LocalName::applet:
    case LocalName::marquee:
    case LocalName::object:
        reconstructActiveFormattingElements();
        insertHtmlElement(tagName, token.attributes);
        activeFormattingElements.pushMarker();
        framesetOk = false;
        return;
    case LocalName::table:
        if (document.mode() != dom::DocumentMode::quirks) {
            closePElementInButtonScope();
        }
        insertHtmlElement(tagName, token.attributes);
        framesetOk = false;
        insertionMode = InsertionMode::inTable;
        return;
    case LocalName::area:
    case LocalName::br:
    case LocalName::embed:
    case LocalName::img:
    case LocalName::keygen:
    case LocalName::wbr:
        return inBodyVoidElement(token.attributes);
    case LocalName::input:
        if (fragmentContextElement != nullptr && isHtml(*fragmentContextElement, LocalName::select)) {
            return;
        }
        if (openElements.hasInScope(LocalName::select, Scope::normal)) {
            openElements.popUntil(LocalName::select);
        }
        reconstructActiveFormattingElements();
        insertHtmlElement(tagName, token.attributes);
        openElements.pop();
        if (!isHiddenInput(token)) {
            framesetOk = false;
        }
        return;
    case LocalName::param:
    case LocalName::source:
    case LocalName::track:
        insertHtmlElement(tagName, token.attributes);
        openElements.pop();
        return;
    case LocalName::hr:
        closePElementInButtonScope();
        if (openElements.hasInScope(LocalName::select, Scope::normal)) {
            generateImpliedEndTags();
        }
        insertHtmlElement(tagName, token.attributes);
        openElements.pop();
        framesetOk = false;
        return;
    case LocalName::image:
        tagName = LocalName::img;
        return processToken(token);
    case LocalName::textarea:
        // Steps 1 to 6.
        insertHtmlElement(tagName, token.attributes);
        skipNextNewline = true;
        tokenizer.switchTo(State::rcdata);
        originalInsertionMode = insertionMode;
        framesetOk = false;
        insertionMode = InsertionMode::text;
        return;
    case LocalName::xmp:
        closePElementInButtonScope();
        reconstructActiveFormattingElements();
        framesetOk = false;
        return parseTextElement(token, State::rawtext);
    case LocalName::iframe:
        framesetOk = false;
        return parseTextElement(token, State::rawtext);
    case LocalName::noembed:
        return parseTextElement(token, State::rawtext);
    case LocalName::noscript:
        if (scripting) {
            return parseTextElement(token, State::rawtext);
        }
        break;
    case LocalName::select:
        if (fragmentContextElement != nullptr && isHtml(*fragmentContextElement, LocalName::select)) {
            return;
        }
        if (openElements.hasInScope(LocalName::select, Scope::normal)) {
            openElements.popUntil(LocalName::select);
            return;
        }
        reconstructActiveFormattingElements();
        insertHtmlElement(tagName, token.attributes);
        framesetOk = false;
        return;
    case LocalName::option:
        if (openElements.hasInScope(LocalName::select, Scope::normal)) {
            generateImpliedEndTags(LocalName::optgroup);
        } else if (isHtml(openElements.currentNode(), LocalName::option)) {
            openElements.pop();
        }
        reconstructActiveFormattingElements();
        insertHtmlElement(tagName, token.attributes);
        return;
    case LocalName::optgroup:
        if (openElements.hasInScope(LocalName::select, Scope::normal)) {
            generateImpliedEndTags();
        } else if (isHtml(openElements.currentNode(), LocalName::option)) {
            openElements.pop();
        }
        reconstructActiveFormattingElements();
        insertHtmlElement(tagName, token.attributes);
        return;
    case LocalName::rb:
    case LocalName::rtc:
        if (openElements.hasInScope(LocalName::ruby, Scope::normal)) {
            generateImpliedEndTags();
        }
        insertHtmlElement(tagName, token.attributes);
        return;
    case LocalName::rp:
    case LocalName::rt:
        if (openElements.hasInScope(LocalName::ruby, Scope::normal)) {
            generateImpliedEndTags(LocalName::rtc);
        }
        insertHtmlElement(tagName, token.attributes);
        return;
    case LocalName::math:
    case LocalName::svg:
        // The math and svg entries: their attributes are adjusted as the element is made (attributeFor).
        reconstructActiveFormattingElements();
        insertForeignElement(tagName, token.attributes,
                             tagName == LocalName::math ? dom::Namespace::mathml : dom::Namespace::svg);
        if (token.selfClosing) {
            openElements.pop();
        }
        return;
    case LocalName::caption:
    case LocalName::col:
    case LocalName::colgroup:
    case LocalName::frame:
    case LocalName::head:
    case LocalName::tbody:
    case LocalName::td:
    case LocalName::tfoot:
    case LocalName::th:
    case LocalName::thead:
    case LocalName::tr:
        return;
    default:
        break;
    }
    // Any other start tag.
    reconstructActiveFormattingElements();
    insertHtmlElement(tagName, token.attributes);
}

// The li entry, and the dd and dt entry, which differs only in the names it closes.
void TreeBuilder::inBodyListItem(const Token& token) {
    // Step 1.
    framesetOk = false;
    // Steps 2 to 4: from the current node up, close an open item of the same kind, stopping at a special element
    // other than address, div and p.
    const bool isListItem = tagName == LocalName::li;
    for (std::size_t index = openElements.size(); index-- > 0;) {
        const dom::Element& node = openElements.at(index);
        const bool closes =
            isListItem ? isHtml(node, LocalName::li) : isHtml(node, LocalName::dd) || isHtml(node, LocalName::dt);
        if (closes) {
            const LocalName name = node.localName();
            generateImpliedEndTags(name);
            openElements.popUntil(name);
            break;
        }
        if (isSpecial(node) && !isHtml(node, LocalName::address) && !isHtml(node, LocalName::div) &&
            !isHtml(node, LocalName::p)) {
            break;
        }
    }
    // Done, and finally.
    closePElementInButtonScope();
    insertHtmlElement(tagName, token.attributes);
}

void TreeBuilder::inBodyAnchor(const Token& token) {
    // An a after the last marker is closed first, even out of scope: "<a href=a>a<table><a href=b>b</table>x" puts
    // the x in the second link.
    if (dom::Element* existingA = activeFormattingElements.findAfterLastMarker(LocalName::a)) {
        runAdoptionAgency();
        activeFormattingElements.remove(*existingA);
        openElements.remove(*existingA);
    }
    inBodyFormattingElement(token);
}

void TreeBuilder::inBodyNobr(const Token& token) {
    reconstructActiveFormattingElements();
    if (openElements.hasInScope(LocalName::nobr, Scope::normal)) {
        runAdoptionAgency();
        reconstructActiveFormattingElements();
    }
    activeFormattingElements.push(insertHtmlElement(tagName, token.attributes), token.attributes);
}

// The b, big, code, em, font, i, s, small, strike, strong, tt and u entry, which ends the a entry too.
void TreeBuilder::inBodyFormattingElement(const Token& token) {
    reconstructActiveFormattingElements();
    activeFormattingElements.push(insertHtmlElement(tagName, token.attributes), token.attributes);
}

// The area, br, embed, img, keygen and wbr entry, which the br end tag also takes without attributes.
void TreeBuilder::inBodyVoidElement(Attributes attributes) {
    reconstructActiveFormattingElements();
    insertHtmlElement(tagName, attributes);
    openElements.pop();
    framesetOk = false;
}

void TreeBuilder::inBodyEndTag(const Token& token) {
    switch (tagName) {
    case LocalName::template_:
        return inHead(token);
    case LocalName::body:
        if (openElements.hasInScope(LocalName::body, Scope::normal)) {
            insertionMode = InsertionMode::afterBody;
        }
        return;
    case LocalName::html:
        if (openElements.hasInScope(LocalName::body, Scope::normal)) {
            insertionMode = InsertionMode::afterBody;
            processToken(token);
        }
        return;
    case LocalName::address:
    case LocalName::article:
    case LocalName::aside:
    case LocalName::blockquote:
    case LocalName::button:
    case LocalName::center:
    case LocalName::details:
    case LocalName::dialog:
    case LocalName::dir:
    case LocalName::div:
    case LocalName::dl:
    case LocalName::fieldset:
    case LocalName::figcaption:
    case LocalName::figure:
    case LocalName::footer:
    case LocalName::header:
    case LocalName::hgroup:
    case LocalName::listing:
    case LocalName::main:
    case LocalName::menu:
    case LocalName::nav:
    case LocalName::ol:
    case LocalName::pre:
    case LocalName::search:
    case LocalName::section:
    case LocalName::select:
    case LocalName::summary:
    case LocalName::ul:
        if (openElements.hasInScope(tagName, Scope::normal)) {
            generateImpliedEndTags();
            openElements.popUntil(tagName);
        }
        return;
    case LocalName::a:
    case LocalName::b:
    case LocalName::big:
    case LocalName::code:
    case LocalName::em:
    case LocalName::font:
    case LocalName::i:
    case LocalName::nobr:
    case LocalName::s:
    case LocalName::small:
    case LocalName::strike:
    case LocalName::strong:
    case LocalName::tt:
    case LocalName::u:
        return runAdoptionAgency();
    case LocalName::applet:
    case LocalName::marquee:
    case LocalName::object:
        if (openElements.hasInScope(tagName, Scope::normal)) {
            generateImpliedEndTags();
            openElements.popUntil(tagName);
            activeFormattingElements.clearToLastMarker();
        }
        return;
    case LocalName::form:
        if (!parsingTemplateContents()) {
            // Steps 1 to 6.
            dom::Element* node = std::exchange(formElement, nullptr);
            if (node == nullptr || !openElements.hasInScope(*node, Scope::normal)) {
                return;
            }
            generateImpliedEndTags();
            openElements.remove(*node);
            return;
        }
        if (openElements.hasInScope(LocalName::form, Scope::normal)) {
            generateImpliedEndTags();
            openElements.popUntil(LocalName::form);
        }
        return;
    case LocalName::p:
        if (!openElements.hasInScope(LocalName::p, Scope::button)) {
            insertHtmlElement(LocalName::p);
        }
        return closePElement();
    case LocalName::li:
        if (openElements.hasInScope(LocalName::li, Scope::listItem)) {
            generateImpliedEndTags(LocalName::li);
            openElements.popUntil(LocalName::li);
        }
        return;
    case LocalName::dd:
    case LocalName::dt:
        if (openElements.hasInScope(tagName, Scope::normal)) {
            generateImpliedEndTags(tagName);
            openElements.popUntil(tagName);
        }
        return;
    case LocalName::h1:
    case LocalName::h2:
    case LocalName::h3:
    case LocalName::h4:
    case LocalName::h5:
    case LocalName::h6:
        if (openElements.hasHeadingInScope()) {
            generateImpliedEndTags();
            openElements.popUntilHeading();
        }
        return;
    case LocalName::br:
        // Acts as a br start tag with no attributes.
        return inBodyVoidElement({});
    default:
        return inBodyAnyOtherEndTag();
    }
}

void TreeBuilder::inBodyAnyOtherEndTag() {
    // Steps 1 to 6: from the current node up, the first HTML element of the token's name is closed, unless a special
    // element comes first.
    for (std::size_t index = openElements.size(); index-- > 0;) {
        dom::Element& node = openElements.at(index);
        if (isHtml(node, tagName)) {
            generateImpliedEndTags(tagName);
            openElements.popUntil(node);
            return;
        }
        if (isSpecial(node)) {
            return;
        }
    }
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-incdata. Its character entry is
// processCharacters' insert. A script's end tag differs from any other only in preparing the script, which waits for
// JS; and only end tags and the end of file come here, the tokenizer being in RCDATA, RAWTEXT or script data.
void TreeBuilder::text(const Token& token) {
    if (token.type == TokenType::endOfFile) {
        openElements.pop();
        insertionMode = originalInsertionMode;
        return processToken(token);
    }
    if (token.type == TokenType::endTag) {
        openElements.pop();
        insertionMode = originalInsertionMode;
    }
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-afterbody
void TreeBuilder::afterBody(const Token& token) {
    const InsertionLocation htmlElement{.parent = &openElements.at(0)};
    switch (token.type) {
    case TokenType::comment:
        return insertComment(token, htmlElement);
    case TokenType::processingInstruction:
        return insertProcessingInstruction(token, htmlElement);
    case TokenType::doctype:
        return;
    case TokenType::startTag:
        if (tagName == LocalName::html) {
            return inBody(token);
        }
        break;
    case TokenType::endTag:
        if (tagName == LocalName::html) {
            if (fragmentContextElement == nullptr) {
                insertionMode = InsertionMode::afterAfterBody;
            }
            return;
        }
        break;
    case TokenType::endOfFile:
        return stopParsing();
    case TokenType::character:
        break;
    }
    insertionMode = InsertionMode::inBody;
    processToken(token);
}

void TreeBuilder::afterBodyCharacters(std::u16string_view characters) {
    const std::size_t whitespace = leadingWhitespace(characters);
    inBodyCharacters(characters.substr(0, whitespace));
    const std::u16string_view rest = characters.substr(whitespace);
    if (rest.empty()) {
        return;
    }
    insertionMode = InsertionMode::inBody;
    processCharacters(rest);
}

// https://html.spec.whatwg.org/multipage/parsing.html#the-after-after-body-insertion-mode
void TreeBuilder::afterAfterBody(const Token& token) {
    switch (token.type) {
    case TokenType::comment:
        return insertComment(token, InsertionLocation{.parent = &document});
    case TokenType::processingInstruction:
        return insertProcessingInstruction(token, InsertionLocation{.parent = &document});
    case TokenType::doctype:
        return inBody(token);
    case TokenType::startTag:
        if (tagName == LocalName::html) {
            return inBody(token);
        }
        break;
    case TokenType::endOfFile:
        return stopParsing();
    case TokenType::endTag:
    case TokenType::character:
        break;
    }
    insertionMode = InsertionMode::inBody;
    processToken(token);
}

// Whitespace by in body's rules, anything else back to in body: the same as after body's characters.
void TreeBuilder::afterAfterBodyCharacters(std::u16string_view characters) {
    afterBodyCharacters(characters);
}

} // namespace html
