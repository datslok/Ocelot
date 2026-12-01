#pragma once

#include "dom/document.h"
#include "html/active_formatting_elements.h"
#include "html/encoding_sniffing.h"
#include "html/open_elements.h"
#include "html/token.h"
#include "html/tokenizer.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace html {

// https://html.spec.whatwg.org/multipage/parsing.html#tree-construction: builds a document from the tokenizer's
// tokens, calling the DOM directly (docs/research/TREE_BUILDER.md). Fed text in chunks as the tokenizer is, so it
// stops wherever the input runs out and goes on when more arrives. Cost per token: a mode's switch and at most a walk
// up the stack of open elements; nothing runs once the page is parsed.
class TreeBuilder {
public:
    // scripting is the spec's scripting flag, so "parser scripting disabled" is its opposite: with it, <noscript>
    // holds text; without it, markup. Scripts themselves never run: there is no JS yet.
    TreeBuilder(dom::Document& document, bool scripting) : document(document), scripting(scripting) {}

    void appendInput(std::u16string_view text) {
        tokenizer.appendInput(text);
    }
    void closeInput() {
        tokenizer.closeInput();
    }

    using WarningReporter = std::function<void(ParseWarning, SourcePosition)>;

    // The encoding the input was decoded with and the confidence in it
    // (https://html.spec.whatwg.org/multipage/parsing.html#concept-encoding-confidence), for the meta step. Without
    // it the confidence is irrelevant: text handed over as text, as the tests' and fragments' is.
    void setEncoding(encoding::Encoding encoding, Confidence givenConfidence) {
        inputEncoding = encoding;
        confidence = givenConfidence;
    }
    Confidence encodingConfidence() const {
        return confidence;
    }

    // Warnings are reported only when someone listens.
    void setWarningReporter(WarningReporter reporter) {
        warningReporter = std::move(reporter);
    }

    // Handles every token the input holds so far; true once the end-of-file token has stopped parsing.
    bool run();

    // https://html.spec.whatwg.org/multipage/parsing.html#initialize-an-html-fragment-parser, this builder's document
    // being the temporary one (tree_builder_fragment.cpp): context's children are parsed into fragment.
    void initializeFragmentParser(dom::Element& context, dom::DocumentFragment& fragment);

private:
    // https://html.spec.whatwg.org/multipage/parsing.html#the-insertion-mode: the modes built so far (ROADMAP.md's
    // tree builder substeps add the rest).
    enum class InsertionMode {
        initial,
        beforeHtml,
        beforeHead,
        inHead,
        inHeadNoscript,
        afterHead,
        inBody,
        text,
        inTable,
        inTableText,
        inCaption,
        inColumnGroup,
        inTableBody,
        inRow,
        inCell,
        inTemplate,
        afterBody,
        inFrameset,
        afterFrameset,
        afterAfterBody,
        afterAfterFrameset,
    };

    // https://html.spec.whatwg.org/multipage/parsing.html#insertion-location
    struct InsertionLocation {
        dom::Node* parent = nullptr;
        dom::Node* referenceChild = nullptr;
        bool operator==(const InsertionLocation&) const = default;
    };

    // https://html.spec.whatwg.org/multipage/parsing.html#pending-text
    struct PendingText {
        InsertionLocation location;
        std::u16string data;
    };

    using Attributes = std::span<const Attribute>;

    // https://html.spec.whatwg.org/multipage/parsing.html#tree-construction-dispatcher: whether a token of this type
    // (its tag the current tagName) goes to the current insertion mode, else to the foreign content rules
    // (tree_builder_foreign_content.cpp).
    bool usesInsertionMode(TokenType type) const;
    // https://html.spec.whatwg.org/multipage/parsing.html#adjusted-current-node: the fragment's context element while
    // the stack holds only the root, else the current node; null while the stack is empty.
    dom::Element* adjustedCurrentNode() const;

    // A token by the rules of the current insertion mode in HTML content, where the modes and the foreign rules
    // reprocess it. A run of characters is handled as one, since the tokenizer joins them: modes that treat
    // whitespace apart split off its leading whitespace and reprocess the rest.
    void processToken(const Token& token);
    void processCharacters(std::u16string_view characters);

    // https://html.spec.whatwg.org/multipage/parsing.html#parsing-main-inforeign
    void foreignContent(const Token& token);
    void foreignContentCharacters(std::u16string_view characters);
    void foreignContentStartTag(const Token& token);
    void foreignContentEndTag(const Token& token);
    // The breakout's pop: to a MathML text integration point, an HTML integration point or an HTML element.
    void popToHtmlContent();
    // The tokenizer's question at <![CDATA[
    // (https://html.spec.whatwg.org/multipage/parsing.html#markup-declaration-open-state): whether there is an adjusted
    // current node outside the HTML namespace, answered after each token, before the tokenizer reads on.
    void updateCdataAllowed();
    // The length of the run's leading "U+0009 CHARACTER TABULATION, U+000A LINE FEED (LF), U+000C FORM FEED (FF),
    // U+000D CARRIAGE RETURN (CR), or U+0020 SPACE", which many modes treat apart from other characters.
    static std::size_t leadingWhitespace(std::u16string_view characters);

    // The modes, in the spec's order (tree_builder_head_modes.cpp, tree_builder_body_modes.cpp): each takes the
    // tokens other than characters, and its ...Characters twin takes a run of characters.
    void initial(const Token& token);
    void initialCharacters(std::u16string_view characters);
    void initialAnythingElse();
    void beforeHtml(const Token& token);
    void beforeHtmlCharacters(std::u16string_view characters);
    void beforeHtmlAnythingElse();
    void beforeHead(const Token& token);
    void beforeHeadCharacters(std::u16string_view characters);
    void beforeHeadAnythingElse();
    void inHead(const Token& token);
    void inHeadStartTag(const Token& token);
    void inHeadScript(const Token& token);
    void inHeadTemplateStartTag(const Token& token);
    void inHeadTemplateEndTag();
    void inHeadCharacters(std::u16string_view characters);
    void inHeadAnythingElse();
    void inHeadNoscript(const Token& token);
    void inHeadNoscriptCharacters(std::u16string_view characters);
    void inHeadNoscriptAnythingElse();
    void afterHead(const Token& token);
    void afterHeadCharacters(std::u16string_view characters);
    void afterHeadAnythingElse();
    void inBody(const Token& token);
    void inBodyCharacters(std::u16string_view characters);
    void inBodyStartTag(const Token& token);
    void inBodyEndTag(const Token& token);
    void inBodyListItem(const Token& token);
    void inBodyVoidElement(Attributes attributes);
    void inBodyAnchor(const Token& token);
    void inBodyNobr(const Token& token);
    void inBodyFormattingElement(const Token& token);
    void inBodyFrameset(const Token& token);
    void inBodyAnyOtherEndTag();
    // https://html.spec.whatwg.org/multipage/parsing.html#adoption-agency-algorithm, for the token whose name is
    // tagName.
    void runAdoptionAgency();
    void adoptIntoFurthestBlock(dom::Element& formattingElement, dom::Element& furthestBlock);
    void text(const Token& token);
    void inTable(const Token& token);
    void inTableCharacters(std::u16string_view characters);
    void inTableAnythingElse(const Token& token);
    void inTableAnythingElseCharacters(std::u16string_view characters);
    void inTableText(const Token& token);
    void inTableTextCharacters(std::u16string_view characters);
    void inCaption(const Token& token);
    void inColumnGroup(const Token& token);
    void inColumnGroupCharacters(std::u16string_view characters);
    void inTableBody(const Token& token);
    void inRow(const Token& token);
    void inTableBodyEndSection(const Token& token);
    void inRowEndRow(const Token& token);
    void inCell(const Token& token);
    void inTemplate(const Token& token);
    void inTemplateStartTag(const Token& token);
    // In template's start tags that pick its content's mode: the current template insertion mode becomes mode, and the
    // token is reprocessed in it.
    void switchTemplateInsertionMode(InsertionMode mode, const Token& token);
    void afterBody(const Token& token);
    void afterBodyCharacters(std::u16string_view characters);
    void afterAfterBody(const Token& token);
    void afterAfterBodyCharacters(std::u16string_view characters);
    // tree_builder_frameset_modes.cpp; after frameset's characters are in frameset's.
    void inFrameset(const Token& token);
    void inFramesetCharacters(std::u16string_view characters);
    void afterFrameset(const Token& token);
    void afterAfterFrameset(const Token& token);
    void afterAfterFramesetCharacters(std::u16string_view characters);

    // https://html.spec.whatwg.org/multipage/parsing.html#creating-and-inserting-nodes (tree_builder_insertion.cpp).
    InsertionLocation appropriatePlaceForInserting(dom::Node* overrideTarget = nullptr) const;
    InsertionLocation fosterParentingTarget(dom::Node* overrideTarget) const;
    // https://html.spec.whatwg.org/multipage/parsing.html#adjusted-insertion-location: the location given, else the
    // appropriate place for inserting a node, sent on to the fragment when it is the fragment parser's root.
    InsertionLocation adjustedInsertionLocation(std::optional<InsertionLocation> location = std::nullopt) const;
    // Blink's depth limit (docs/research/FRAGMENTS.md), a spec difference: with stackDepth elements open counting the
    // new one, an element or comment past the limit goes to its parent's parent, so the tree stops growing deeper.
    InsertionLocation limitDepth(InsertionLocation location, std::size_t stackDepth) const;
    // Elements below the root an element may nest: the spec sets none, but layout recurses down the tree. Blink's and
    // Firefox's number, which pages see, and the spec issue's (whatwg/html#3732): a constant, not a setting.
    static constexpr std::size_t maximumDepth = 512;
    dom::Element& createElementForToken(dom::LocalName localName, Attributes attributes, dom::Namespace namespaceUri,
                                        dom::Node& intendedParent);
    void insertElementAt(dom::Element& element, std::optional<InsertionLocation> overrideLocation = std::nullopt);
    dom::Element& insertForeignElement(dom::LocalName localName, Attributes attributes, dom::Namespace namespaceUri);
    static dom::Attribute attributeFor(const Attribute& attribute, dom::Namespace namespaceUri,
                                       dom::LocalNameTable& names);
    dom::Element& insertHtmlElement(dom::LocalName localName, Attributes attributes = {});
    void insertCharacters(std::u16string_view data);
    void flushPendingText();
    void insertComment(const Token& token, std::optional<InsertionLocation> location = std::nullopt);
    void insertProcessingInstruction(const Token& token, std::optional<InsertionLocation> location = std::nullopt);
    void appendMissingAttributes(dom::Element& element, Attributes attributes);
    // "Is a Document node and has an element child", which no insertion may add a second element to.
    static bool isDocumentWithElementChild(const dom::Node& node);
    // An input start tag whose type attribute is an ASCII case-insensitive match for "hidden".
    static bool isHiddenInput(const Token& token);

    // https://html.spec.whatwg.org/multipage/parsing.html#generic-raw-text-element-parsing-algorithm and the RCDATA
    // one: which is the tokenizer state.
    void parseTextElement(const Token& token, State tokenizerState);
    // https://html.spec.whatwg.org/multipage/parsing.html#generate-implied-end-tags, with an HTML element's name left
    // out when given.
    void generateImpliedEndTags(std::optional<dom::LocalName> except = std::nullopt);
    void generateAllImpliedEndTagsThoroughly();
    // https://html.spec.whatwg.org/multipage/parsing.html#close-a-p-element
    void closePElement();
    void closePElementInButtonScope();
    // https://html.spec.whatwg.org/multipage/parsing.html#reconstruct-the-active-formatting-elements
    void reconstructActiveFormattingElements();
    // https://html.spec.whatwg.org/multipage/parsing.html#clear-the-stack-back-to-a-table-context and its table body
    // and table row twins: pops until the current node is an HTML element with one of these names.
    void clearStackBackTo(std::initializer_list<dom::LocalName> localNames);
    void clearStackBackToTableBodyContext();
    // https://html.spec.whatwg.org/multipage/parsing.html#close-the-cell
    void closeTheCell();
    bool hasCellInTableScope() const;
    // https://html.spec.whatwg.org/multipage/parsing.html#reset-the-insertion-mode-appropriately
    void resetInsertionModeAppropriately();
    // https://html.spec.whatwg.org/multipage/parsing.html#parsing-template-contents
    bool parsingTemplateContents() const;
    // https://html.spec.whatwg.org/multipage/parsing.html#current-template-insertion-mode, and popping it. A template
    // on the stack of open elements always has its mode on this stack, so neither is called on an empty one; both
    // throw std::logic_error if they are.
    InsertionMode currentTemplateInsertionMode() const;
    void popTemplateInsertionMode();
    // https://html.spec.whatwg.org/multipage/parsing.html#stop-parsing
    void stopParsing();
    // In head's meta start tag, after inserting it: the encoding it declares, if the confidence lets it.
    void processMetaEncoding(const Token& meta);
    // https://html.spec.whatwg.org/multipage/parsing.html#change-the-encoding
    void changeTheEncoding(encoding::Encoding newEncoding);

    // The temporary document when parsing a fragment.
    dom::Document& document;
    bool scripting;
    // https://html.spec.whatwg.org/multipage/parsing.html#fragment-context-element
    dom::Element* fragmentContextElement = nullptr;
    // https://html.spec.whatwg.org/multipage/parsing.html#insertion-target-redirection-map: without the sanitizer and
    // shadow roots it holds at most one entry, the fragment parser's root, whose insertions go to the fragment.
    struct Redirection {
        const dom::Node* from = nullptr;
        InsertionLocation to;
    };
    std::optional<Redirection> insertionTargetRedirection;
    Tokenizer tokenizer;
    encoding::Encoding inputEncoding = encoding::Encoding::utf8;
    Confidence confidence = Confidence::irrelevant;
    WarningReporter warningReporter;

    InsertionMode insertionMode = InsertionMode::initial;
    InsertionMode originalInsertionMode = InsertionMode::initial;
    OpenElements openElements;
    // https://html.spec.whatwg.org/multipage/parsing.html#stack-of-template-insertion-modes: one per open template.
    std::vector<InsertionMode> templateInsertionModes;
    ActiveFormattingElements activeFormattingElements;
    dom::Element* headElement = nullptr;
    dom::Element* formElement = nullptr;
    bool framesetOk = true;
    // https://html.spec.whatwg.org/multipage/parsing.html#foster-parent: set only while in table hands a token to in
    // body.
    bool fosterParenting = false;
    // https://html.spec.whatwg.org/multipage/parsing.html#concept-pending-table-char-tokens, as one run.
    std::u16string pendingTableCharacters;
    std::optional<PendingText> pendingText;
    // The tag token's name as an id, looked up once per token; "image" sets it to img before reprocessing.
    dom::LocalName tagName{};
    // A LF starting the next token is dropped: after <pre>, <listing> and <textarea>.
    bool skipNextNewline = false;
    bool stopped = false;
};

// A whole document's text at once: the tests' way in.
void parseDocument(std::u16string_view text, dom::Document& document, bool scripting);

// The bytes decoded and handed to the tokenizer at a time, so the UTF-16 text never holds the whole page: the input
// stream drops what it consumed. 64 KiB, between Firefox's reads of 1 KiB and Chromium's pipe of 512 KiB.
inline constexpr std::size_t decodeChunkLength = 64 * 1024;

// A whole document's bytes, sniffed, decoded and parsed: the parser's input byte stream
// (https://html.spec.whatwg.org/multipage/parsing.html#the-input-byte-stream), filled in one task since every byte
// is here (https://html.spec.whatwg.org/multipage/document-lifecycle.html#navigate-html); --headless's way in. Gives
// the encoding decoded with and the confidence parsing ended at; the Document keeps none until document.characterSet
// (phase 7).
SniffedEncoding parseDocumentBytes(std::span<const std::uint8_t> bytes, dom::Document& document,
                                   const SniffOptions& options);

// The same bytes sniffed and decoded whole as parseDocumentBytes decodes them, unparsed: view source's text
// (docs/research/VIEW_SOURCE.md). Costs the text, 2 bytes a character.
std::u16string decodeDocumentBytes(std::span<const std::uint8_t> bytes, const SniffOptions& options);

// https://html.spec.whatwg.org/multipage/parsing.html#html-fragment-parsing-algorithm for an element target, without
// declarative shadow roots, scripts or a sanitizer: text parsed as context's children, into a new fragment of
// context's document. context is left as it was.
dom::DocumentFragment& parseFragment(std::u16string_view text, dom::Element& context, bool scripting);

} // namespace html
