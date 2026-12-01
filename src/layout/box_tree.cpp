#include "layout/box_tree.h"

#include "dom/character_data.h"

#include <string_view>
#include <vector>

namespace layout {

namespace {

// https://drafts.csswg.org/css-text-3/#white-space-processing: spaces, tabs and segment breaks (the parser has
// turned CR LF into LF).
bool isDocumentWhiteSpace(char16_t character) {
    return character == u' ' || character == u'\t' || character == u'\n';
}

// CSS 2.1 §9.2.2.1: text that would collapse away entirely, making no anonymous box of its own.
bool collapsesAway(const Box& box) {
    if (box.kind != BoxKind::text || box.style->inherited->whiteSpaceCollapse != css::WhiteSpaceCollapse::collapse) {
        return false;
    }
    for (const char16_t character : box.node->as<dom::Text>()->data()) {
        if (!isDocumentWhiteSpace(character)) {
            return false;
        }
    }
    return true;
}

void append(Box& parent, Box& child) {
    child.parent = &parent;
    child.nextSibling = nullptr;
    if (parent.lastChild != nullptr) {
        parent.lastChild->nextSibling = &child;
    } else {
        parent.firstChild = &child;
    }
    parent.lastChild = &child;
}

// https://dom.spec.whatwg.org/#document-element
const dom::Element* documentElement(const dom::Document& document) {
    for (const dom::Node* child = document.firstChild(); child != nullptr; child = child->nextSibling()) {
        if (const dom::Element* element = child->as<dom::Element>()) {
            return element;
        }
    }
    return nullptr;
}

// What an element shown makes, by its display. br's newline is HTML's rule by tag, as its other defaults
// (css/default_style.h).
BoxKind kindOf(const dom::Element& element, const css::ComputedStyle& style) {
    if (style.box->display != css::Display::inline_) {
        return BoxKind::block;
    }
    return element.is(dom::Namespace::html, dom::LocalName::br) ? BoxKind::lineBreak : BoxKind::inline_;
}

} // namespace

class BoxTreeBuilder {
public:
    BoxTreeBuilder(BoxTree& boxTree, css::StyleResolver& styleResolver) : tree(boxTree), resolver(styleResolver) {}

    void build(const dom::Document& document);

private:
    // An element whose children are still being walked, and the next of them.
    struct Open {
        Box* box;
        const dom::Node* nextChild;
    };

    Box& make(Box box) {
        return tree.boxes.emplace_back(box);
    }

    Box* boxFor(const dom::Node& node, const css::ComputedStyle& parentStyle);
    void wrapInlinesBesideBlocks(Box& block);

    BoxTree& tree;
    css::StyleResolver& resolver;
};

void BoxTreeBuilder::build(const dom::Document& document) {
    Box& viewport = make({.kind = BoxKind::viewport, .style = &resolver.initialStyle(), .childrenInline = false});
    const dom::Element* root = documentElement(document);
    if (root == nullptr) {
        return;
    }
    const css::ComputedStyle& rootStyle = resolver.resolve(*root, resolver.initialStyle());
    if (rootStyle.box->display == css::Display::none) {
        return;
    }
    // https://drafts.csswg.org/css-display-3/#root: the root element's display is blockified.
    Box& rootBox = make({.kind = BoxKind::block, .node = root, .style = &rootStyle});
    append(viewport, rootBox);
    std::vector<Open> open{{.box = &rootBox, .nextChild = root->firstChild()}};
    while (!open.empty()) {
        Open& top = open.back();
        if (top.nextChild == nullptr) {
            if (top.box->kind == BoxKind::block) {
                wrapInlinesBesideBlocks(*top.box);
            }
            open.pop_back();
            continue;
        }
        const dom::Node& child = *top.nextChild;
        top.nextChild = child.nextSibling();
        Box* box = boxFor(child, *top.box->style);
        if (box == nullptr) {
            continue;
        }
        append(*top.box, *box);
        // Pushed last: top no longer refers to a live element of open once it grows.
        if (box->kind == BoxKind::block || box->kind == BoxKind::inline_) {
            open.push_back({.box = box, .nextChild = child.firstChild()});
        }
    }
}

// The box a child node makes: none for display: none, an empty text node, a comment or another node.
Box* BoxTreeBuilder::boxFor(const dom::Node& node, const css::ComputedStyle& parentStyle) {
    if (const dom::Text* text = node.as<dom::Text>()) {
        if (text->data().empty()) {
            return nullptr;
        }
        return &make({.kind = BoxKind::text, .node = text, .style = &parentStyle});
    }
    const dom::Element* element = node.as<dom::Element>();
    if (element == nullptr) {
        return nullptr;
    }
    const css::ComputedStyle& style = resolver.resolve(*element, parentStyle);
    if (style.box->display == css::Display::none) {
        return nullptr;
    }
    return &make({.kind = kindOf(*element, style), .node = element, .style = &style});
}

// https://www.w3.org/TR/CSS2/visuren.html#anonymous-block-level: when a block's children mix block-level and
// inline-level boxes, each run of inline-level ones goes into an anonymous block, unless it is white space that
// collapses away (§9.2.2.1), which makes no box. Its boxes stay made, unlinked: a few bytes each.
void BoxTreeBuilder::wrapInlinesBesideBlocks(Box& block) {
    bool hasBlockChild = false;
    for (const Box* child = block.firstChild; child != nullptr; child = child->nextSibling) {
        hasBlockChild = hasBlockChild || child->isBlockLevel();
    }
    block.childrenInline = !hasBlockChild;
    if (!hasBlockChild) {
        return;
    }
    Box* child = block.firstChild;
    block.firstChild = nullptr;
    block.lastChild = nullptr;
    while (child != nullptr) {
        if (child->isBlockLevel()) {
            Box* next = child->nextSibling;
            append(block, *child);
            child = next;
            continue;
        }
        Box* runStart = child;
        bool collapses = true;
        while (child != nullptr && !child->isBlockLevel()) {
            collapses = collapses && collapsesAway(*child);
            child = child->nextSibling;
        }
        if (collapses) {
            continue;
        }
        Box& anonymous = make({.kind = BoxKind::block, .style = &resolver.anonymousBlock(*block.style)});
        append(block, anonymous);
        for (Box* inlineBox = runStart; inlineBox != child;) {
            Box* next = inlineBox->nextSibling;
            append(anonymous, *inlineBox);
            inlineBox = next;
        }
    }
}

BoxTree::BoxTree(const dom::Document& document, css::StyleResolver& resolver) {
    BoxTreeBuilder(*this, resolver).build(document);
}

} // namespace layout
