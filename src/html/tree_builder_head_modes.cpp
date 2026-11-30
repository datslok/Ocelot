#include "html/tree_builder.h"

#include "html/doctype_quirks.h"

// The insertion modes from "initial" to "after head"
// (https://html.spec.whatwg.org/multipage/parsing.html#the-initial-insertion-mode to
// #the-after-head-insertion-mode), each entry in the spec's order. Parse errors are not reported yet: tree
// construction errors have no codes, and the tests only count them.

namespace html {

namespace {

using dom::LocalName;

bool isStartTag(const Token& token) {
    return token.type == TokenType::startTag;
}

bool isEndTag(const Token& token) {
    return token.type == TokenType::endTag;
}

// "An end tag whose tag name is one of: "head", "body", "html", "br"": before html and before head treat these as
// anything else.
bool isHeadBodyHtmlOrBr(LocalName name) {
    return name == LocalName::head || name == LocalName::body || name == LocalName::html || name == LocalName::br;
}

} // namespace

// https://html.spec.whatwg.org/multipage/parsing.html#the-initial-insertion-mode
void TreeBuilder::initial(const Token& token) {
    if (token.type == TokenType::comment) {
        return insertComment(token, InsertionLocation{.parent = &document});
    }
    if (token.type == TokenType::processingInstruction) {
        return insertProcessingInstruction(token, InsertionLocation{.parent = &document});
    }
    if (token.type == TokenType::doctype) {
        const Doctype& doctype = token.doctype;
        dom::DocumentType& node = document.createDocumentType(
            doctype.name.value_or(u""), doctype.publicIdentifier.value_or(u""), doctype.systemIdentifier.value_or(u""));
        bool hasDoctypeOrElement = false;
        for (const dom::Node* child = document.firstChild(); child != nullptr; child = child->nextSibling()) {
            hasDoctypeOrElement = hasDoctypeOrElement || child->nodeType() == dom::NodeType::documentType ||
                                  child->nodeType() == dom::NodeType::element;
        }
        if (!hasDoctypeOrElement) {
            dom::append(node, document);
        }
        // No document is an iframe srcdoc document before iframes, and the parser can always change the mode before
        // fragment parsing, so the mode follows the DOCTYPE alone.
        document.setMode(documentModeFor(doctype));
        insertionMode = InsertionMode::beforeHtml;
        return;
    }
    initialAnythingElse();
    processToken(token);
}

void TreeBuilder::initialCharacters(std::u16string_view characters) {
    const std::u16string_view rest = characters.substr(leadingWhitespace(characters));
    if (rest.empty()) {
        return;
    }
    initialAnythingElse();
    processCharacters(rest);
}

// No DOCTYPE: quirks mode (no iframe srcdoc documents yet, as above). The caller reprocesses the token.
void TreeBuilder::initialAnythingElse() {
    document.setMode(dom::DocumentMode::quirks);
    insertionMode = InsertionMode::beforeHtml;
}

// https://html.spec.whatwg.org/multipage/parsing.html#the-before-html-insertion-mode
void TreeBuilder::beforeHtml(const Token& token) {
    if (token.type == TokenType::doctype) {
        return;
    }
    if (token.type == TokenType::comment) {
        return insertComment(token, InsertionLocation{.parent = &document});
    }
    if (token.type == TokenType::processingInstruction) {
        return insertProcessingInstruction(token, InsertionLocation{.parent = &document});
    }
    if (isStartTag(token) && tagName == LocalName::html) {
        dom::Element& element = createElementForToken(tagName, token.attributes, dom::Namespace::html, document);
        insertElementAt(element, InsertionLocation{.parent = &document});
        openElements.push(element);
        insertionMode = InsertionMode::beforeHead;
        return;
    }
    if (isEndTag(token) && !isHeadBodyHtmlOrBr(tagName)) {
        return;
    }
    beforeHtmlAnythingElse();
    processToken(token);
}

void TreeBuilder::beforeHtmlCharacters(std::u16string_view characters) {
    const std::u16string_view rest = characters.substr(leadingWhitespace(characters));
    if (rest.empty()) {
        return;
    }
    beforeHtmlAnythingElse();
    processCharacters(rest);
}

void TreeBuilder::beforeHtmlAnythingElse() {
    dom::Element& element = document.createElement(dom::Namespace::html, LocalName::html);
    insertElementAt(element, InsertionLocation{.parent = &document});
    openElements.push(element);
    insertionMode = InsertionMode::beforeHead;
}

// https://html.spec.whatwg.org/multipage/parsing.html#the-before-head-insertion-mode
void TreeBuilder::beforeHead(const Token& token) {
    if (token.type == TokenType::comment) {
        return insertComment(token);
    }
    if (token.type == TokenType::processingInstruction) {
        return insertProcessingInstruction(token);
    }
    if (token.type == TokenType::doctype) {
        return;
    }
    if (isStartTag(token) && tagName == LocalName::html) {
        return inBody(token);
    }
    if (isStartTag(token) && tagName == LocalName::head) {
        headElement = &insertHtmlElement(tagName, token.attributes);
        insertionMode = InsertionMode::inHead;
        return;
    }
    if (isEndTag(token) && !isHeadBodyHtmlOrBr(tagName)) {
        return;
    }
    beforeHeadAnythingElse();
    processToken(token);
}

void TreeBuilder::beforeHeadCharacters(std::u16string_view characters) {
    const std::u16string_view rest = characters.substr(leadingWhitespace(characters));
    if (rest.empty()) {
        return;
    }
    beforeHeadAnythingElse();
    processCharacters(rest);
}

void TreeBuilder::beforeHeadAnythingElse() {
    headElement = &insertHtmlElement(LocalName::head);
    insertionMode = InsertionMode::inHead;
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inhead
void TreeBuilder::inHead(const Token& token) {
    switch (token.type) {
    case TokenType::comment:
        return insertComment(token);
    case TokenType::processingInstruction:
        return insertProcessingInstruction(token);
    case TokenType::doctype:
        return;
    case TokenType::startTag:
        return inHeadStartTag(token);
    case TokenType::endTag:
        if (tagName == LocalName::head) {
            openElements.pop();
            insertionMode = InsertionMode::afterHead;
            return;
        }
        if (tagName == LocalName::template_) {
            // Templates' contents, marker and modes come with ROADMAP.md's tree builder substep 5; until then the end
            // tag closes the element and resets the mode: steps 1, 7 and 10 of the spec's 10.
            if (openElements.containsHtml(LocalName::template_)) {
                generateAllImpliedEndTagsThoroughly();
                openElements.popUntil(LocalName::template_);
                resetInsertionModeAppropriately();
            }
            return;
        }
        if (tagName == LocalName::body || tagName == LocalName::html || tagName == LocalName::br) {
            break;
        }
        return;
    case TokenType::character:
    case TokenType::endOfFile:
        break;
    }
    inHeadAnythingElse();
    processToken(token);
}

void TreeBuilder::inHeadStartTag(const Token& token) {
    switch (tagName) {
    case LocalName::html:
        return inBody(token);
    case LocalName::base:
    case LocalName::basefont:
    case LocalName::bgsound:
    case LocalName::link:
    // A meta's charset changes the encoding with ROADMAP.md's late <meta charset> step.
    case LocalName::meta:
        insertHtmlElement(tagName, token.attributes);
        openElements.pop();
        return;
    case LocalName::title:
        return parseTextElement(token, State::rcdata);
    case LocalName::noscript:
        if (scripting) {
            return parseTextElement(token, State::rawtext);
        }
        insertHtmlElement(tagName, token.attributes);
        insertionMode = InsertionMode::inHeadNoscript;
        return;
    case LocalName::noframes:
    case LocalName::style:
        return parseTextElement(token, State::rawtext);
    case LocalName::script:
        return inHeadScript(token);
    case LocalName::template_:
        // Its contents, the formatting marker and the template modes come with ROADMAP.md's tree builder substep 5;
        // until then it is inserted as an element holding its children, and frameset-ok is cleared (step 3).
        framesetOk = false;
        insertHtmlElement(tagName, token.attributes);
        return;
    case LocalName::head:
        return;
    default:
        inHeadAnythingElse();
        processToken(token);
        return;
    }
}

// The script start tag's steps. Its parser document, intended document, force async and already started (steps 2
// to 6) matter only when scripts run, which waits for JS: until then no script runs, as if each were already started.
void TreeBuilder::inHeadScript(const Token& token) {
    // Steps 1, 7 to 10.
    dom::Element& element =
        createElementForToken(tagName, token.attributes, dom::Namespace::html, *appropriatePlaceForInserting().parent);
    insertElementAt(element);
    openElements.push(element);
    tokenizer.switchTo(State::scriptData);
    originalInsertionMode = insertionMode;
    insertionMode = InsertionMode::text;
}

void TreeBuilder::inHeadCharacters(std::u16string_view characters) {
    const std::size_t whitespace = leadingWhitespace(characters);
    insertCharacters(characters.substr(0, whitespace));
    const std::u16string_view rest = characters.substr(whitespace);
    if (rest.empty()) {
        return;
    }
    inHeadAnythingElse();
    processCharacters(rest);
}

void TreeBuilder::inHeadAnythingElse() {
    openElements.pop();
    insertionMode = InsertionMode::afterHead;
}

// https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inheadnoscript
void TreeBuilder::inHeadNoscript(const Token& token) {
    if (token.type == TokenType::doctype) {
        return;
    }
    if (isStartTag(token) && tagName == LocalName::html) {
        return inBody(token);
    }
    if (isEndTag(token) && tagName == LocalName::noscript) {
        openElements.pop();
        insertionMode = InsertionMode::inHead;
        return;
    }
    const bool headTag = tagName == LocalName::basefont || tagName == LocalName::bgsound ||
                         tagName == LocalName::link || tagName == LocalName::meta || tagName == LocalName::noframes ||
                         tagName == LocalName::style;
    if (token.type == TokenType::comment || token.type == TokenType::processingInstruction ||
        (isStartTag(token) && headTag)) {
        return inHead(token);
    }
    if (isStartTag(token) && (tagName == LocalName::head || tagName == LocalName::noscript)) {
        return;
    }
    if (isEndTag(token) && tagName != LocalName::br) {
        return;
    }
    inHeadNoscriptAnythingElse();
    processToken(token);
}

void TreeBuilder::inHeadNoscriptCharacters(std::u16string_view characters) {
    const std::size_t whitespace = leadingWhitespace(characters);
    inHeadCharacters(characters.substr(0, whitespace));
    const std::u16string_view rest = characters.substr(whitespace);
    if (rest.empty()) {
        return;
    }
    inHeadNoscriptAnythingElse();
    processCharacters(rest);
}

void TreeBuilder::inHeadNoscriptAnythingElse() {
    openElements.pop();
    insertionMode = InsertionMode::inHead;
}

// https://html.spec.whatwg.org/multipage/parsing.html#the-after-head-insertion-mode
void TreeBuilder::afterHead(const Token& token) {
    if (token.type == TokenType::comment) {
        return insertComment(token);
    }
    if (token.type == TokenType::processingInstruction) {
        return insertProcessingInstruction(token);
    }
    if (token.type == TokenType::doctype) {
        return;
    }
    if (isStartTag(token)) {
        switch (tagName) {
        case LocalName::html:
            return inBody(token);
        case LocalName::body:
            insertHtmlElement(tagName, token.attributes);
            framesetOk = false;
            insertionMode = InsertionMode::inBody;
            return;
        // frameset waits for its modes (ROADMAP.md's tree builder substep 5) and is anything else until then.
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
            openElements.push(*headElement);
            inHead(token);
            openElements.remove(*headElement);
            return;
        case LocalName::head:
            return;
        default:
            break;
        }
    }
    if (isEndTag(token)) {
        if (tagName == LocalName::template_) {
            return inHead(token);
        }
        if (tagName != LocalName::body && tagName != LocalName::html && tagName != LocalName::br) {
            return;
        }
    }
    afterHeadAnythingElse();
    processToken(token);
}

void TreeBuilder::afterHeadCharacters(std::u16string_view characters) {
    const std::size_t whitespace = leadingWhitespace(characters);
    insertCharacters(characters.substr(0, whitespace));
    const std::u16string_view rest = characters.substr(whitespace);
    if (rest.empty()) {
        return;
    }
    afterHeadAnythingElse();
    processCharacters(rest);
}

void TreeBuilder::afterHeadAnythingElse() {
    insertHtmlElement(LocalName::body);
    framesetOk = true;
    insertionMode = InsertionMode::inBody;
}

} // namespace html
