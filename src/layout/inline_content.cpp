#include "layout/inline_content.h"

#include "dom/character_data.h"

#include <optional>

namespace layout {

namespace {

constexpr char16_t lineFeed = u'\n';
constexpr char16_t objectReplacement = 0xFFFC;

// https://drafts.csswg.org/css-text-3/#white-space-processing: spaces, tabs and segment breaks (the parser has turned
// CR LF into LF).
bool isWhiteSpace(char16_t character) {
    return character == u' ' || character == u'\t' || character == lineFeed;
}

class Collector {
public:
    explicit Collector(InlineContent& out) : content(out) {}

    void add(const Box& box);
    void close(const Box& box) {
        addItem(InlineItemKind::closeBox, box, u"");
    }

private:
    void addItem(InlineItemKind kind, const Box& box, std::u16string_view text) {
        const auto start = static_cast<std::uint32_t>(content.text.size());
        content.text += text;
        content.items.push_back(
            {.kind = kind, .box = &box, .start = start, .end = static_cast<std::uint32_t>(content.text.size())});
    }
    void addText(const Box& box);

    InlineContent& content;
    // The string so far ends in a collapsible space, which a collapsible space after it joins (rule 4), whatever
    // element either is in.
    bool afterCollapsibleSpace = false;
};

void Collector::add(const Box& box) {
    switch (box.kind) {
    case BoxKind::text:
        addText(box);
        return;
    case BoxKind::lineBreak:
        addItem(InlineItemKind::forcedBreak, box, std::u16string_view(&lineFeed, 1));
        break;
    case BoxKind::block:
        addItem(InlineItemKind::block, box, std::u16string_view(&objectReplacement, 1));
        break;
    default:
        addItem(InlineItemKind::openBox, box, u"");
        // Opening a box changes nothing about the spaces either side of it.
        return;
    }
    afterCollapsibleSpace = false;
}

/*
 * https://drafts.csswg.org/css-text-3/#white-space-phase-1 for white-space-collapse: collapse, its four rules in one
 * pass: spaces and tabs around a segment break go (1), the break becomes a space (2, §4.1.3), tabs become spaces (3),
 * and a space after a collapsible space goes (4): any run of white space is one space. §4.1.3 removes the break
 * instead next to a zero-width space or between East Asian wide characters; those wait for East Asian Width data.
 * Preserved text is kept as it is, its spaces not collapsible, so a collapsible space after one stays.
 */
void Collector::addText(const Box& box) {
    const std::u16string& data = box.node->as<dom::Text>()->data();
    if (box.style->inherited->whiteSpaceCollapse == css::WhiteSpaceCollapse::preserve) {
        addItem(InlineItemKind::text, box, data);
        afterCollapsibleSpace = false;
        return;
    }
    std::u16string collapsed;
    for (const char16_t character : data) {
        if (!isWhiteSpace(character)) {
            collapsed += character;
            afterCollapsibleSpace = false;
        } else if (!afterCollapsibleSpace) {
            collapsed += u' ';
            afterCollapsibleSpace = true;
        }
    }
    addItem(InlineItemKind::text, box, collapsed);
}

// The box after box among block's inline descendants in tree order, closing each inline box climbed out of; null
// after the last.
const Box* nextBox(const Box* box, const Box& block, Collector& collector) {
    if (box->kind == BoxKind::inline_ && box->firstChild != nullptr) {
        return box->firstChild;
    }
    if (box->kind == BoxKind::inline_) {
        collector.close(*box);
    }
    while (box->nextSibling == nullptr) {
        box = box->parent;
        if (box == &block) {
            return nullptr;
        }
        collector.close(*box);
    }
    return box->nextSibling;
}

// UAX 14's breaks, less the soft ones inside text-wrap-mode: nowrap: CSS Text 3 §5 lets the nearest common ancestor of
// the two characters decide; the character before the break's item decides here, as Chromium's at a break.
std::vector<unicode::BreakOpportunity> breaksOf(const InlineContent& content) {
    std::vector<unicode::BreakOpportunity> breaks;
    unicode::LineBreaker breaker(content.text);
    std::size_t item = 0;
    while (const std::optional<unicode::BreakOpportunity> opportunity = breaker.next()) {
        if (!opportunity->mandatory) {
            const std::size_t before = opportunity->position - 1;
            while (content.items[item].end <= before) {
                ++item;
            }
            if (content.items[item].box->style->inherited->textWrapMode == css::TextWrapMode::nowrap) {
                continue;
            }
        }
        breaks.push_back(*opportunity);
    }
    return breaks;
}

} // namespace

InlineContent collectInlineContent(const Box& block) {
    InlineContent content;
    Collector collector(content);
    for (const Box* box = block.firstChild; box != nullptr; box = nextBox(box, block, collector)) {
        collector.add(*box);
    }
    content.breaks = breaksOf(content);
    return content;
}

} // namespace layout
