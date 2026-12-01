#include "layout/inline_layout.h"

#include "layout/box_sides.h"
#include "layout/inline_content.h"
#include "text/line_metrics.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace layout {

namespace {

constexpr char16_t lineFeed = u'\n';
// Every tab left in the content is preserved: collapsing ones became spaces (layout/inline_content.h).
constexpr char16_t tab = u'\t';

// A character's advance in a face at a size, in px: shaped alone.
double advanceOf(text::LoadedFace& face, float pixelSize, char16_t character) {
    std::vector<text::ShapedGlyph> glyphs;
    face.shaper().shape(std::span(&character, 1), glyphs);
    double units = 0;
    for (const text::ShapedGlyph& glyph : glyphs) {
        units += glyph.xAdvance;
    }
    return units * pixelSize / face.unitsPerEm();
}

// How far a line reaches above and below its baseline, whole px as Blink's font metrics.
struct Extent {
    int above = 0;
    int below = 0;

    void include(const Extent& other) {
        above = std::max(above, other.above);
        below = std::max(below, other.below);
    }
};

// https://www.w3.org/TR/CSS2/visudet.html#leading with line-height: normal: the font's line height, its leading split
// half above and half below, the half above floored as Blink's.
Extent extentOf(const text::LoadedFace* face, float pixelSize) {
    if (face == nullptr) {
        return {};
    }
    const text::PixelLineMetrics metrics = text::pixelLineMetrics(face->lineMetrics(), face->unitsPerEm(), pixelSize);
    const int leading = metrics.lineHeight - metrics.ascent - metrics.descent;
    const int above = metrics.ascent + leading / 2;
    return {.above = above, .below = metrics.lineHeight - above};
}

// A text item shaped in its face: null when there is none, drawing nothing and taking no width.
struct ShapedItem {
    const text::LoadedFace* face = nullptr;
    float pixelSize = 0;
    std::vector<text::ShapedGlyph> glyphs;
};

class LineLayout {
public:
    LineLayout(const Box& block, LayoutUnit width, LayoutUnit left, LayoutUnit top, FontCache& fonts,
               const LayOutBlock& layOutBlock, BlockStack& stack, std::vector<Fragment>& out);

    void run();

private:
    void shape(FontCache& fonts);
    bool isCollapsibleSpace(std::size_t position) const;
    std::size_t skipSpaces(std::size_t position, std::size_t end) const;
    std::size_t contentEnd(std::size_t start, std::size_t end) const;
    double widthOf(std::size_t start, std::size_t end) const {
        return prefixWidths[end] - prefixWidths[start];
    }
    void measureTabs(FontCache& fonts);
    double tabStopAfter(double pen, std::size_t tabPosition) const;
    double lineWidth(std::size_t lineStart, std::size_t end) const;
    void fill(std::size_t start, std::size_t end);
    void addLine(std::size_t start, std::size_t end);
    void addRun(const InlineItem& item, const ShapedItem& shaped, std::size_t start, std::size_t end,
                std::size_t lineStart, const Extent& extent);
    void addBlock(const InlineItem& item);

    const Box& block;
    InlineContent content;
    std::vector<ShapedItem> shaped;
    // Each character's item, and the width of the text before each position, in px.
    std::vector<std::uint32_t> itemOf;
    std::vector<double> prefixWidths;
    // The tabs' positions in order, and the block's space and 0.5ch in px, measured only when there are tabs.
    std::vector<std::uint32_t> tabs;
    double tabSpace = 0;
    double minimumTabShift = 0;
    Extent strut;
    LayoutUnit availableWidth;
    LayoutUnit left;
    LayoutUnit top;
    const LayOutBlock& layOutBlock;
    BlockStack& stack;
    std::vector<Fragment>& out;
    // The top of the line being added.
    LayoutUnit lineTop;
};

LineLayout::LineLayout(const Box& containingBlock, LayoutUnit width, LayoutUnit contentLeft, LayoutUnit contentTop,
                       FontCache& fonts, const LayOutBlock& blockLayout, BlockStack& blockStack,
                       std::vector<Fragment>& fragments)
    : block(containingBlock), content(collectInlineContent(containingBlock)), availableWidth(width), left(contentLeft),
      top(contentTop), layOutBlock(blockLayout), stack(blockStack), out(fragments) {
    // §10.8.1: every line starts with the block's own font, a zero-width strut.
    const css::InheritedStyle& style = *block.style->inherited;
    strut = extentOf(fonts.face(faceKeyFor(style)), style.fontSize);
    shape(fonts);
    measureTabs(fonts);
}

// https://drafts.csswg.org/css-text-3/#tab-size-property: a tab size counts the space of the tab's nearest block
// container, this block; whose ch the 0.5ch is the spec leaves open, and the block's is taken, as Ladybird
// (docs/research/TAB_STOPS.md).
void LineLayout::measureTabs(FontCache& fonts) {
    for (std::size_t position = 0; position < content.text.size(); ++position) {
        if (content.text[position] == tab) {
            tabs.push_back(static_cast<std::uint32_t>(position));
        }
    }
    const css::InheritedStyle& style = *block.style->inherited;
    text::LoadedFace* face = fonts.face(faceKeyFor(style));
    if (tabs.empty() || face == nullptr) {
        return;
    }
    tabSpace = advanceOf(*face, style.fontSize, u' ');
    minimumTabShift = advanceOf(*face, style.fontSize, u'0') / 2;
}

// https://drafts.csswg.org/css-text-3/#white-space-phase-2: the tab at tabPosition, its pen at pen from the block's
// content edge, shifts the next glyph to the next tab stop, a multiple of the tab size; nearer than 0.5ch, the stop
// after. A tab size of 0 renders no tab. The content edge is the line's start until text-indent and floats exist.
double LineLayout::tabStopAfter(double pen, std::size_t tabPosition) const {
    const InlineItem& item = content.items[itemOf[tabPosition]];
    const double tabSize = item.box->style->inherited->tabSize * tabSpace;
    if (tabSize <= 0) {
        return pen;
    }
    double stop = (std::floor(pen / tabSize) + 1) * tabSize;
    if (stop - pen < minimumTabShift) {
        stop += tabSize;
    }
    return stop;
}

// The width of a line's content from its start to end, tabs shifted to their stops: the prefix sums between the
// line's tabs, a tab's own glyph's width skipped, so a line costs O(its tabs), and text without tabs no more than the
// sums.
double LineLayout::lineWidth(std::size_t lineStart, std::size_t end) const {
    double pen = 0;
    std::size_t position = lineStart;
    for (auto next = std::ranges::lower_bound(tabs, lineStart); next != tabs.end() && *next < end; ++next) {
        pen = tabStopAfter(pen + widthOf(position, *next), *next);
        position = *next + 1;
    }
    return pen + widthOf(position, end);
}

// Each text item shaped alone in its face, its glyphs' advances summed into each character's width. A cluster's width
// is its first character's. Shaped per item, not across items of one font as Chromium: no kerning between elements.
void LineLayout::shape(FontCache& fonts) {
    itemOf.assign(content.text.size(), 0);
    std::vector<double> widths(content.text.size(), 0);
    shaped.resize(content.items.size());
    for (std::size_t index = 0; index < content.items.size(); ++index) {
        const InlineItem& item = content.items[index];
        std::fill(itemOf.begin() + item.start, itemOf.begin() + item.end, static_cast<std::uint32_t>(index));
        if (item.kind != InlineItemKind::text || item.start == item.end) {
            continue;
        }
        const css::InheritedStyle& style = *item.box->style->inherited;
        text::LoadedFace* face = fonts.face(faceKeyFor(style));
        if (face == nullptr) {
            continue;
        }
        ShapedItem& result = shaped[index];
        result.face = face;
        result.pixelSize = style.fontSize;
        face->shaper().shape(std::span(content.text).subspan(item.start, item.end - item.start), result.glyphs);
        const double scale = static_cast<double>(style.fontSize) / face->unitsPerEm();
        for (text::ShapedGlyph& glyph : result.glyphs) {
            glyph.cluster += item.start;
            widths[glyph.cluster] += glyph.xAdvance * scale;
        }
    }
    prefixWidths.assign(content.text.size() + 1, 0);
    for (std::size_t position = 0; position < widths.size(); ++position) {
        prefixWidths[position + 1] = prefixWidths[position] + widths[position];
    }
}

bool LineLayout::isCollapsibleSpace(std::size_t position) const {
    const InlineItem& item = content.items[itemOf[position]];
    return content.text[position] == u' ' && item.kind == InlineItemKind::text &&
           item.box->style->inherited->whiteSpaceCollapse == css::WhiteSpaceCollapse::collapse;
}

// https://drafts.csswg.org/css-text-3/#white-space-phase-2 step 1: collapsible spaces at a line's start are removed.
std::size_t LineLayout::skipSpaces(std::size_t position, std::size_t end) const {
    while (position < end && isCollapsibleSpace(position)) {
        ++position;
    }
    return position;
}

// Where a line's content ends: before the collapsible spaces that hang at its end (phase II steps 3 and 4) and the
// line feed of a forced break, which takes no width.
std::size_t LineLayout::contentEnd(std::size_t start, std::size_t end) const {
    if (end > start && content.text[end - 1] == lineFeed) {
        --end;
    }
    while (end > start && isCollapsibleSpace(end - 1)) {
        --end;
    }
    return end;
}

void LineLayout::run() {
    // The text between blocks inside inlines is filled into lines; each block takes the place after them.
    std::size_t start = 0;
    for (const InlineItem& item : content.items) {
        if (item.kind == InlineItemKind::block) {
            fill(start, item.start);
            addBlock(item);
            start = item.end;
        }
    }
    fill(start, content.text.size());
}

// Lines filled greedily (CSS's default text-wrap: wrap): each break opportunity taken while the content before it,
// hanging spaces left out, fits; a word that fits on no line overflows on its own. The end is a forced break.
void LineLayout::fill(std::size_t segmentStart, std::size_t end) {
    std::vector<unicode::BreakOpportunity> breaks;
    for (const unicode::BreakOpportunity& opportunity : content.breaks) {
        if (opportunity.position > segmentStart && opportunity.position < end) {
            breaks.push_back(opportunity);
        }
    }
    if (end > segmentStart) {
        breaks.push_back({.position = end, .mandatory = true});
    }
    const double available = availableWidth.toPixels();
    std::size_t start = skipSpaces(segmentStart, end);
    std::optional<std::size_t> fit;
    for (const unicode::BreakOpportunity& opportunity : breaks) {
        if (opportunity.position <= start) {
            continue;
        }
        if (fit && lineWidth(start, contentEnd(start, opportunity.position)) > available) {
            addLine(start, *fit);
            start = skipSpaces(*fit, end);
            fit.reset();
            if (opportunity.position <= start) {
                continue;
            }
        }
        if (opportunity.mandatory) {
            addLine(start, opportunity.position);
            start = skipSpaces(opportunity.position, end);
            continue;
        }
        fit = opportunity.position;
    }
}

// https://www.w3.org/TR/CSS2/visuren.html#inline-formatting: a line of the content from start to end. A line of
// collapsed spaces alone is as if it did not exist (§9.4.2): fill never makes one, its start past them; a line of a
// forced break alone exists, empty.
void LineLayout::addLine(std::size_t start, std::size_t end) {
    const std::size_t lineEnd = contentEnd(start, end);
    Extent extent = strut;
    for (std::size_t index = itemOf[start]; index < content.items.size() && content.items[index].start < lineEnd;
         ++index) {
        if (shaped[index].face != nullptr && content.items[index].end > start) {
            extent.include(extentOf(shaped[index].face, shaped[index].pixelSize));
        }
    }
    lineTop = stack.placeLine(LayoutUnit::fromInt(extent.above + extent.below));
    for (std::size_t index = itemOf[start]; index < content.items.size() && content.items[index].start < lineEnd;
         ++index) {
        const InlineItem& item = content.items[index];
        const std::size_t runStart = std::max<std::size_t>(start, item.start);
        const std::size_t runEnd = std::min<std::size_t>(lineEnd, item.end);
        if (item.kind == InlineItemKind::text && runStart < runEnd) {
            addRun(item, shaped[index], runStart, runEnd, start, extent);
        }
    }
}

// The run of a text item on a line: its glyphs from runStart to runEnd, placed after the line's text before them.
void LineLayout::addRun(const InlineItem& item, const ShapedItem& shapedItem, std::size_t runStart, std::size_t runEnd,
                        std::size_t lineStart, const Extent& extent) {
    TextRun run{.face = shapedItem.face,
                .pixelSize = shapedItem.pixelSize,
                .baseline = LayoutUnit::fromInt(extent.above),
                .characters = content.text.substr(runStart, runEnd - runStart)};
    // The pen counts from the line's start, as tab stops do; each glyph is placed from the run's left.
    const double runLeft = lineWidth(lineStart, runStart);
    if (shapedItem.face != nullptr) {
        const double scale = static_cast<double>(shapedItem.pixelSize) / shapedItem.face->unitsPerEm();
        double pen = runLeft;
        for (const text::ShapedGlyph& glyph : shapedItem.glyphs) {
            if (glyph.cluster < runStart || glyph.cluster >= runEnd) {
                continue;
            }
            // A tab draws nothing (as Firefox's and Ladybird's): it only moves the pen. The shaper gives each
            // character one glyph, so the tab's moves it once.
            if (content.text[glyph.cluster] == tab) {
                pen = tabStopAfter(pen, glyph.cluster);
                continue;
            }
            run.glyphs.push_back({.glyph = glyph.glyph,
                                  .x = static_cast<float>(pen - runLeft + glyph.xOffset * scale),
                                  .y = static_cast<float>(-glyph.yOffset * scale)});
            pen += glyph.xAdvance * scale;
        }
    }
    out.push_back({.box = item.box,
                   .x = left + LayoutUnit::fromPixels(static_cast<float>(runLeft)),
                   .y = top + lineTop,
                   .width = LayoutUnit::fromPixels(static_cast<float>(lineWidth(lineStart, runEnd) - runLeft)),
                   .height = LayoutUnit::fromInt(extent.above + extent.below),
                   .text = std::move(run)});
}

// A block inside an inline, at the full width below the lines before it, its margins collapsing with those around it
// as Chromium's (InlineLayoutAlgorithm::PlaceBlockInInline): the strut waiting goes into it, its end strut on out.
// Chromium also makes the lines around it real when the inline has inline-axis padding, border or margin; ours draw
// none until a page can set them (docs/research/BLOCK_IN_INLINE.md).
void LineLayout::addBlock(const InlineItem& item) {
    const Sides margin = toUnits(item.box->style->box->margin);
    BlockResult result = layOutBlock(*item.box, availableWidth);
    result.fragment.x = left + margin.left;
    result.fragment.y = top + stack.placeBlock(margin.top, margin.bottom, result);
    out.push_back(std::move(result.fragment));
}

} // namespace

void layoutLines(const Box& block, LayoutUnit contentWidth, LayoutUnit left, LayoutUnit top, FontCache& fonts,
                 const LayOutBlock& layOutBlock, BlockStack& stack, std::vector<Fragment>& out) {
    LineLayout(block, contentWidth, left, top, fonts, layOutBlock, stack, out).run();
}

} // namespace layout
