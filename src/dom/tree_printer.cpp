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

std::string elementName(const Element& element) {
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

void printNode(const Node& node, std::size_t depth, std::string& out) {
    const std::string indent = "| " + std::string(2 * depth, ' ');
    if (const Element* element = node.as<Element>()) {
        out += indent + "<" + elementName(*element) + ">\n";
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
    } else {
        throw std::logic_error("printTree: a document or fragment inside a tree");
    }
}

} // namespace

std::string printTree(const Node& parent) {
    std::string out;
    std::size_t depth = 0;
    const Node* node = parent.firstChild();
    while (node != nullptr) {
        printNode(*node, depth, out);
        if (node->firstChild() != nullptr) {
            node = node->firstChild();
            ++depth;
            continue;
        }
        // Up to the nearest node with a next sibling, or back to parent when the walk is done.
        while (node != &parent && node->nextSibling() == nullptr) {
            node = node->parent();
            --depth;
        }
        node = node == &parent ? nullptr : node->nextSibling();
    }
    return out;
}

} // namespace dom
