#pragma once

#include "dom/character_data.h"
#include "dom/document_fragment.h"
#include "dom/document_type.h"
#include "dom/element.h"
#include "dom/local_name_table.h"
#include "dom/microtask_queue.h"
#include "dom/namespace.h"
#include "dom/node.h"
#include "dom/node_pool.h"
#include "dom/select_state.h"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

namespace dom {

// https://dom.spec.whatwg.org/#concept-document-mode
enum class DocumentMode : std::uint8_t { noQuirks, quirks, limitedQuirks };

// https://dom.spec.whatwg.org/#interface-document: the tree's root, and the one factory of its nodes, which it owns
// and frees all at once with itself (docs/architecture/dom.md). It never moves, since every node points to it.
class Document final : public Node {
public:
    static constexpr NodeType classType = NodeType::document;

    Document() : Node(classType, *this), names(&ownNames), microtasks(&ownMicrotasks) {}
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    DocumentMode mode() const {
        return documentMode;
    }
    void setMode(DocumentMode mode) {
        documentMode = mode;
    }

    // A page's source shown as a document (html/view_source.h), styled by its own sheet after HTML's, as Chromium's
    // Document::IsViewSource. No spec defines it.
    bool isViewSource() const {
        return viewSource;
    }
    void setViewSource() {
        viewSource = true;
    }

    // The page's microtask queue (dom/microtask_queue.h), shared with its inert template document and its fragment
    // parsers' temporary documents.
    MicrotaskQueue& microtaskQueue() {
        return *microtasks;
    }

    LocalNameTable& localNames() {
        return *names;
    }
    const LocalNameTable& localNames() const {
        return *names;
    }

    // https://dom.spec.whatwg.org/#concept-create-element without custom elements, which come with JS; an element's
    // interface (HTMLDivElement and the rest) comes with the bindings. An HTML template gets its contents.
    Element& createElement(Namespace namespaceUri, LocalName localName);
    Text& createText(std::u16string data) {
        return texts.make(CreationKey(), *this, std::move(data));
    }
    Comment& createComment(std::u16string data) {
        return comments.make(CreationKey(), *this, std::move(data));
    }
    ProcessingInstruction& createProcessingInstruction(std::u16string target, std::u16string data) {
        return processingInstructions.make(CreationKey(), *this, std::move(target), std::move(data));
    }
    DocumentType& createDocumentType(std::u16string name, std::u16string publicId, std::u16string systemId) {
        return documentTypes.make(CreationKey(), *this, std::move(name), std::move(publicId), std::move(systemId));
    }
    DocumentFragment& createDocumentFragment() {
        return fragments.make(CreationKey(), *this, nullptr);
    }

    // A new document that interns its names in this one's table and queues its microtasks in this one's queue: the
    // fragment parser's temporary document, whose tags are interned there and whose elements are made here.
    std::unique_ptr<Document> createDocumentSharingNames() {
        // Not std::make_unique: the constructor is private.
        return std::unique_ptr<Document>(new Document(CreationKey(), *this, false));
    }

    // https://html.spec.whatwg.org/multipage/scripting.html#template-contents of an HTML template made by this
    // document; null for any other element.
    DocumentFragment* templateContents(const Element& element) const;

    // The state an option or select of this document keeps (dom/select_state.h), made the first time it is asked
    // for; the find forms give null for an element that never had any.
    OptionState& optionState(const Element& option) {
        return optionStates[&option];
    }
    const OptionState* findOptionState(const Element& option) const;
    SelectState& selectState(const Element& select) {
        return selectStates[&select];
    }
    SelectedcontentState& selectedcontentState(const Element& selectedcontent) {
        return selectedcontentStates[&selectedcontent];
    }
    const SelectedcontentState* findSelectedcontentState(const Element& selectedcontent) const;

private:
    // A document reading its names from page's table and queueing its microtasks in page's queue: the inert document
    // that holds page's template contents, or the fragment parser's temporary document.
    Document(CreationKey, Document& page, bool isInert)
        : Node(classType, *this), names(page.names), microtasks(page.microtasks), inert(isInert) {}

    // https://html.spec.whatwg.org/multipage/scripting.html#appropriate-template-contents-owner-document
    Document& appropriateTemplateContentsOwnerDocument();

    DocumentMode documentMode = DocumentMode::noQuirks;
    bool viewSource = false;
    // The table this document's names are interned in: its own, or for an inert or temporary document the page's,
    // since the tree builder interns a tag in its parser's document and may create its element in another.
    LocalNameTable ownNames;
    LocalNameTable* names;
    MicrotaskQueue ownMicrotasks;
    MicrotaskQueue* microtasks;
    // https://html.spec.whatwg.org/multipage/scripting.html#associated-inert-template-document, made with the first
    // template, so a page without one pays nothing; true for the inert document itself, which is its own.
    std::unique_ptr<Document> inertTemplateDocument;
    bool inert = false;
    // Each template's contents, by the template: a lookup per template rather than a link in every element (8 bytes
    // of each element's 88 for what few elements are). Only looked up, never iterated, so its address order never
    // shows; phase 7's moving collector rehashes it.
    std::unordered_map<const Element*, TreePointer<DocumentFragment>> templateContentsByHost;
    // By the element, as the template contents and for the same reasons.
    std::unordered_map<const Element*, OptionState> optionStates;
    std::unordered_map<const Element*, SelectState> selectStates;
    std::unordered_map<const Element*, SelectedcontentState> selectedcontentStates;
    NodePool<Element> elements;
    NodePool<Text> texts;
    NodePool<Comment> comments;
    NodePool<ProcessingInstruction> processingInstructions;
    NodePool<DocumentType> documentTypes;
    NodePool<DocumentFragment> fragments;
};

} // namespace dom
