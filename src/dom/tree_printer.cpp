#include "dom/tree_printer.h"

#include "base/utf8.h"
#include "dom/document.h"

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace dom {

namespace {

// An attribute in a namespace is printed with the namespace's usual prefix and a space, as xlink href.
std::string attributeName(const Document& document, const Attribute& attribute) {
    const std::string localName = base::encodeUtf8(document.localNames().text(attribute.localName));
    switch (attribute.namespaceUri) {
    case Namespace::xlink:
        return "xlink " + localName;
    case Namespace::xml:
        return "xml " + localName;
    case Namespace::xmlns:
        return "xmlns " + localName;
    default:
        return localName;
    }
}

void printAttributes(const Element& element, const std::string& indent, std::string& out) {
    std::vector<std::pair<std::string, std::string>> lines;
    for (const Attribute& attribute : element.attributes()) {
        lines.emplace_back(attributeName(element.nodeDocument(), attribute), base::encodeUtf8(attribute.value));
    }
    // Sorted by the printed name, by bytes, as the tests' own harness sorts.
    std::ranges::sort(lines);
    for (const auto& [name, value] : lines) {
        out += indent + "  " + name + "=\"" + value + "\"\n";
    }
}

std::string doctypeLine(const DocumentType& doctype) {
    std::string line = "<!DOCTYPE " + base::encodeUtf8(doctype.name());
    if (!doctype.publicId().empty() || !doctype.systemId().empty()) {
        line += " \"" + base::encodeUtf8(doctype.publicId()) + "\" \"" + base::encodeUtf8(doctype.systemId()) + "\"";
    }
    return line + ">";
}

// A template's contents: what the tests print as "content" below it.
const DocumentFragment* templateContentsOf(const Node& node) {
    const Element* element = node.as<Element>();
    return element != nullptr ? element->nodeDocument().templateContents(*element) : nullptr;
}

void printNode(const Node& node, std::size_t depth, std::string& out) {
    const std::string indent = "| " + std::string(2 * depth, ' ');
    if (const Element* element = node.as<Element>()) {
        out += indent + "<" + printedName(*element) + ">\n";
        printAttributes(*element, indent, out);
    } else if (const Text* text = node.as<Text>()) {
        out += indent + "\"" + base::encodeUtf8(text->data()) + "\"\n";
    } else if (const Comment* comment = node.as<Comment>()) {
        out += indent + "<!-- " + base::encodeUtf8(comment->data()) + " -->\n";
    } else if (const DocumentType* doctype = node.as<DocumentType>()) {
        out += indent + doctypeLine(*doctype) + "\n";
    } else if (const ProcessingInstruction* instruction = node.as<ProcessingInstruction>()) {
        out += indent + "<?" + base::encodeUtf8(instruction->target()) + " " + base::encodeUtf8(instruction->data()) +
               "?>\n";
    } else if (const DocumentFragment* fragment = node.as<DocumentFragment>(); fragment && fragment->host()) {
        out += indent + "content\n";
    } else {
        throw std::logic_error("printTree: a document or fragment inside a tree");
    }
}

struct PendingNode {
    const Node* node;
    std::size_t depth;
};

// Pushed last to first, so the first comes off the stack first.
void pushChildren(const Node& parent, std::size_t depth, std::vector<PendingNode>& pending) {
    for (const Node* child = parent.lastChild(); child != nullptr; child = child->previousSibling()) {
        pending.push_back({.node = child, .depth = depth});
    }
}

} // namespace

std::string printedName(const Element& element) {
    const std::string localName = base::encodeUtf8(element.nodeDocument().localNames().text(element.localName()));
    switch (element.namespaceUri()) {
    case Namespace::svg:
        return "svg " + localName;
    case Namespace::mathml:
        return "math " + localName;
    default:
        return localName;
    }
}

// The nodes still to print wait on a stack rather than in recursion, so no depth overflows the call stack. A template
// is followed by its contents, then its own children, as the tests' harness prints it.
std::string printTree(const Node& parent) {
    std::string out;
    std::vector<PendingNode> pending;
    pushChildren(parent, 0, pending);
    while (!pending.empty()) {
        const auto [node, depth] = pending.back();
        pending.pop_back();
        printNode(*node, depth, out);
        pushChildren(*node, depth + 1, pending);
        if (const DocumentFragment* contents = templateContentsOf(*node)) {
            pending.push_back({.node = contents, .depth = depth + 1});
        }
    }
    return out;
}

} // namespace dom
