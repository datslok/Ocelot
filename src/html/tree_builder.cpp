#include "html/tree_builder.h"

namespace html {

bool TreeBuilder::run() {
    while (!stopped) {
        const Token* token = tokenizer.nextToken();
        if (token == nullptr) {
            return false;
        }
        processToken(*token);
        // https://html.spec.whatwg.org/multipage/parsing.html#stop-parsing: every mode ends at the end-of-file token.
        stopped = token->type == TokenType::endOfFile;
    }
    return true;
}

void TreeBuilder::processToken([[maybe_unused]] const Token& token) {}

void parseDocument(std::u16string_view text, dom::Document& document, bool scripting) {
    TreeBuilder builder(document, scripting);
    builder.appendInput(text);
    builder.closeInput();
    builder.run();
}

} // namespace html
