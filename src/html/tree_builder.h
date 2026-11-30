#pragma once

#include "dom/document.h"
#include "html/token.h"
#include "html/tokenizer.h"

#include <string_view>

namespace html {

// https://html.spec.whatwg.org/multipage/parsing.html#tree-construction: builds a document from the tokenizer's
// tokens, calling the DOM directly (docs/research/TREE_BUILDER.md). Fed text in chunks as the tokenizer is, so it
// stops wherever the input runs out and goes on when more arrives.
class TreeBuilder {
public:
    // scripting is the spec's scripting flag: whether <noscript> holds markup (off) or text (on).
    TreeBuilder(dom::Document& document, bool scripting) : document(document), scripting(scripting) {}

    void appendInput(std::u16string_view text) {
        tokenizer.appendInput(text);
    }
    void closeInput() {
        tokenizer.closeInput();
    }

    // Handles every token the input holds so far; true once the end-of-file token has stopped parsing.
    bool run();

private:
    // The insertion modes come in ROADMAP.md's next pieces; until then every token is dropped.
    void processToken(const Token& token);

    [[maybe_unused]] dom::Document& document;
    [[maybe_unused]] bool scripting;
    Tokenizer tokenizer;
    bool stopped = false;
};

// A whole document's text at once: the tests' and --headless's way in.
void parseDocument(std::u16string_view text, dom::Document& document, bool scripting);

} // namespace html
