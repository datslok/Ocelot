#include "layout/box_tree_printer.h"

#include "base/utf8.h"
#include "dom/character_data.h"
#include "dom/element.h"
#include "dom/tree_printer.h"

#include <cstddef>
#include <format>
#include <unordered_map>
#include <vector>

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

// Each box's fragments in layout order (a text box's runs, a line each), found by its box: looked up only, never
// walked, so the map's order never shows (rule 10).
using FragmentsByBox = std::unordered_map<const Box*, std::vector<const Fragment*>>;

FragmentsByBox fragmentsOf(const Fragment* viewport) {
    FragmentsByBox found;
    std::vector<const Fragment*> pending;
    if (viewport != nullptr) {
        pending.push_back(viewport);
    }
    while (!pending.empty()) {
        const Fragment* fragment = pending.back();
        pending.pop_back();
        found[fragment->box].push_back(fragment);
        // Pushed last first, so they come off in order.
        for (auto child = fragment->children.rbegin(); child != fragment->children.rend(); ++child) {
            pending.push_back(&*child);
        }
    }
    return found;
}

// " at (x,y) size WxH" for a box with a fragment; a text box's runs on lines of their own below it, one level deeper:
// "text run at (x,y) width W: "text"".
std::string placeOf(const Box& box, const FragmentsByBox& fragments, std::size_t depth) {
    const auto found = fragments.find(&box);
    if (found == fragments.end()) {
        return "\n";
    }
    std::string out;
    for (const Fragment* fragment : found->second) {
        const std::string at = " at (" + toString(fragment->x) + "," + toString(fragment->y) + ")";
        if (!fragment->text) {
            out += at + " size " + toString(fragment->width) + "x" + toString(fragment->height);
            continue;
        }
        out += "\n" + std::string(2 * (depth + 1), ' ') + "text run" + at + " width " + toString(fragment->width) +
               ": \"" + escaped(base::encodeUtf8(fragment->text->characters)) + "\"";
    }
    return out + "\n";
}

} // namespace

std::string printBoxTree(const BoxTree& tree) {
    return printBoxTree(tree, nullptr);
}

std::string printBoxTree(const BoxTree& tree, const Fragment* viewport) {
    const FragmentsByBox fragments = fragmentsOf(viewport);
    std::string out;
    const Box* box = &tree.viewport();
    std::size_t depth = 0;
    while (box != nullptr) {
        out += std::string(2 * depth, ' ') + describe(*box) + placeOf(*box, fragments, depth);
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
