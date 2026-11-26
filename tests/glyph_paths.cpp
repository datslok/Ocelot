#include "glyph_paths.h"

#include <format>
#include <vector>

namespace test {

namespace {

// std::format's shortest form, as Python's repr: 10 for 10.0, 5.5; -0 as 0, as Python's int(-0.0) gives.
std::string numberText(float value) {
    return std::format("{}", value == 0 ? 0.0f : value);
}

void addPoint(std::string& text, text::Point point) {
    text += " " + numberText(point.x) + " " + numberText(point.y);
}

} // namespace

std::string pathText(const text::GlyphOutline& outline) {
    std::vector<text::PathSegment> segments;
    text::appendSegments(outline, segments);
    std::string text;
    for (const text::PathSegment& segment : segments) {
        text += text.empty() ? "" : " ";
        switch (segment.kind) {
        case text::SegmentKind::MoveTo:
            text += "M";
            addPoint(text, segment.end);
            break;
        case text::SegmentKind::LineTo:
            text += "L";
            addPoint(text, segment.end);
            break;
        case text::SegmentKind::QuadTo:
            text += "Q";
            addPoint(text, segment.control);
            addPoint(text, segment.end);
            break;
        case text::SegmentKind::Close:
            text += "Z";
            break;
        }
    }
    return text;
}

} // namespace test
