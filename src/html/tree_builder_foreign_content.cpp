#include "html/tree_builder.h"

#include "base/ascii.h"
#include "html/element_categories.h"
#include "html/foreign_names.h"

#include <algorithm>
#include <string>

// The tree construction dispatcher and the rules for parsing tokens in foreign content: SVG and MathML inside HTML
// (docs/research/FOREIGN_CONTENT.md).

namespace html {

using dom::LocalName;

dom::Element* TreeBuilder::adjustedCurrentNode() const {
    if (openElements.empty()) {
        return nullptr;
    }
    if (fragmentContextElement != nullptr && openElements.size() == 1) {
        return fragmentContextElement;
    }
    return &openElements.currentNode();
}

bool TreeBuilder::usesInsertionMode(TokenType type) const {
    const dom::Element* node = adjustedCurrentNode();
    // The stack of open elements is empty, or the adjusted current node is an HTML element.
    if (node == nullptr || node->namespaceUri() == dom::Namespace::html) {
        return true;
    }
    const bool startTag = type == TokenType::startTag;
    // A MathML text integration point with a start tag other than mglyph and malignmark, or with characters.
    if (isMathmlTextIntegrationPoint(*node) &&
        ((startTag && tagName != LocalName::mglyph && tagName != LocalName::malignmark) ||
         type == TokenType::character)) {
        return true;
    }
    // A MathML annotation-xml with an svg start tag.
    if (node->is(dom::Namespace::mathml, LocalName::annotationXml) && startTag && tagName == LocalName::svg) {
        return true;
    }
    // An HTML integration point with a start tag or characters.
    if (isHtmlIntegrationPoint(*node) && (startTag || type == TokenType::character)) {
        return true;
    }
    // The end of the file.
    return type == TokenType::endOfFile;
}

void TreeBuilder::updateCdataAllowed() {
    const dom::Element* node = adjustedCurrentNode();
    tokenizer.setCdataAllowed(node != nullptr && node->namespaceUri() != dom::Namespace::html);
}

void TreeBuilder::foreignContent(const Token& token) {
    switch (token.type) {
    case TokenType::comment:
        return insertComment(token);
    case TokenType::processingInstruction:
        return insertProcessingInstruction(token);
    case TokenType::doctype:
        return;
    case TokenType::startTag:
        return foreignContentStartTag(token);
    case TokenType::endTag:
        return foreignContentEndTag(token);
    case TokenType::character:
    case TokenType::endOfFile:
        // The dispatcher sends both elsewhere: characters to foreignContentCharacters, the end of the file to the
        // insertion mode.
        return processToken(token);
    }
}

// A run of characters at once: each NUL becomes U+FFFD, and any character other than whitespace and NUL sets
// frameset-ok to "not ok".
void TreeBuilder::foreignContentCharacters(std::u16string_view characters) {
    const bool onlyWhitespaceAndNul = std::ranges::all_of(characters, [](char16_t character) {
        return character == u'\0' || base::isAsciiWhitespace(char32_t{character});
    });
    if (!onlyWhitespaceAndNul) {
        framesetOk = false;
    }
    if (characters.find(u'\0') == std::u16string_view::npos) {
        return insertCharacters(characters);
    }
    std::u16string replaced(characters);
    std::ranges::replace(replaced, char16_t{0}, char16_t{0xFFFD});
    insertCharacters(replaced);
}

void TreeBuilder::popToHtmlContent() {
    while (!isMathmlTextIntegrationPoint(openElements.currentNode()) &&
           !isHtmlIntegrationPoint(openElements.currentNode()) &&
           openElements.currentNode().namespaceUri() != dom::Namespace::html) {
        openElements.pop();
    }
}

void TreeBuilder::foreignContentStartTag(const Token& token) {
    // The breakout start tags: pop to HTML content, then reprocess in the insertion mode.
    const bool fontHasColorFaceOrSize =
        tagName == LocalName::font && std::ranges::any_of(token.attributes, [](const Attribute& attribute) {
            return attribute.name == u"color" || attribute.name == u"face" || attribute.name == u"size";
        });
    if (isForeignBreakoutStartTag(tagName, fontHasColorFaceOrSize)) {
        popToHtmlContent();
        return processToken(token);
    }
    // Any other start tag. Steps 1 and 3, adjusting MathML and SVG attributes, and step 4, adjusting foreign ones,
    // are made as the element is (attributeFor), by its namespace, which is the adjusted current node's.
    const dom::Namespace namespaceUri = adjustedCurrentNode()->namespaceUri();
    LocalName localName = tagName;
    // Step 2.
    if (namespaceUri == dom::Namespace::svg) {
        if (const std::optional<LocalName> adjusted = adjustedSvgTagName(token.name)) {
            localName = *adjusted;
        }
    }
    // Step 5.
    insertForeignElement(localName, token.attributes, namespaceUri);
    // Step 6. A self-closing SVG script acts as its end tag, which pops it and, with no script engine, does nothing
    // more: so both cases pop.
    if (token.selfClosing) {
        openElements.pop();
    }
}

void TreeBuilder::foreignContentEndTag(const Token& token) {
    // The breakout end tags.
    if (tagName == LocalName::br || tagName == LocalName::p) {
        popToHtmlContent();
        return processToken(token);
    }
    // An SVG script's end tag pops it; processing the script waits for a script engine.
    if (tagName == LocalName::script && openElements.currentNode().is(dom::Namespace::svg, LocalName::script)) {
        openElements.pop();
        return;
    }
    // Any other end tag. Steps 1 and 2 (a parse error when the current node's name differs).
    std::size_t index = openElements.size() - 1;
    const dom::LocalNameTable& names = document.localNames();
    while (true) {
        const dom::Element& node = openElements.at(index);
        // Step 3 (the fragment case).
        if (index == 0) {
            return;
        }
        // Step 4: the token's name is lowered already, so comparing ignoring ASCII case is comparing it with the
        // node's name lowered.
        if (base::equalsIgnoringAsciiCase(names.text(node.localName()), token.name)) {
            openElements.popUntil(node);
            return;
        }
        // Steps 5 and 6.
        --index;
        if (openElements.at(index).namespaceUri() == dom::Namespace::html) {
            break;
        }
    }
    // Step 7.
    processToken(token);
}

} // namespace html
