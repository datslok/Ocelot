#include "layout/box_tree_printer.h"

#include "base/utf8.h"
#include "dom/character_data.h"
#include "dom/element.h"
#include "dom/tree_printer.h"

#include <cstddef>
#include <format>

namespace layout {

namespace {

// Text on one line: line breaks, tabs, quotes, backslashes and other control characters escaped.
std::string escaped(const std::string& text) {
    std::string out;
    for (const char character : text) {
        if (character == '\n') {
            out += "\\n";
        } else if (character == '\t') {
            out += "\\t";
        } else if (character == '"' || character == '\\') {
            out += '\\';
            out += character;
        } else if (static_cast<unsigned char>(character) < 0x20 || character == 0x7F) {
            out += std::format("\\x{:02X}", static_cast<unsigned char>(character));
        } else {
            out += character;
        }
    }
    return out;
}

std::string elementName(const Box& box) {
    return "<" + dom::printedName(*box.node->as<dom::Element>()) + ">";
}

std::string describe(const Box& box) {
    switch (box.kind) {
    case BoxKind::viewport:
        return "Viewport";
    case BoxKind::block:
        return box.node != nullptr ? "Block " + elementName(box) : "Block (anonymous)";
    case BoxKind::inline_:
        return "Inline " + elementName(box);
    case BoxKind::lineBreak:
        return "LineBreak " + elementName(box);
    case BoxKind::text:
        return "Text \"" + escaped(base::encodeUtf8(box.node->as<dom::Text>()->data())) + "\"";
    }
    return {};
}

} // namespace

std::string printBoxTree(const BoxTree& tree) {
    std::string out;
    const Box* box = &tree.viewport();
    std::size_t depth = 0;
    while (box != nullptr) {
        out += std::string(2 * depth, ' ') + describe(*box) + "\n";
        if (box->firstChild != nullptr) {
            box = box->firstChild;
            ++depth;
            continue;
        }
        // Up past every last child, then on to the next sibling; past the viewport, done.
        while (box != nullptr && box->nextSibling == nullptr) {
            box = box->parent;
            depth = depth == 0 ? 0 : depth - 1;
        }
        if (box != nullptr) {
            box = box->nextSibling;
        }
    }
    return out;
}

} // namespace layout
