#include "app/paragraph_view.h"

#include "app/system_font_files.h"
#include "text/draw_text.h"
#include "text/loaded_face.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

namespace app {

namespace {

// README's first paragraph. Kept out of clang-format, which splits a u"..." held by a constant over and over.
// clang-format off
constexpr std::u16string_view readmeParagraph =
    u"Ocelot is a web browser written from scratch in C++23: its own HTML, CSS, layout, "
    u"painting, networking and JavaScript engine. Fast and capable, with a built-in ad "
    u"blocker and plugins written in JavaScript.";
// clang-format on

// CSS's default `body { margin: 8px }` (HTML's rendering section).
constexpr std::int32_t margin = 8;

} // namespace

void visit(ParagraphSettings& settings, core::SettingsVisitor& visitor) {
    // Blink clamps font sizes to 10000 px (kMaximumAllowedFontSize); glyphs past the rasterizer's 2048 px masks
    // draw nothing.
    visitor.field("Size", settings.size, {.min = 1, .max = 10000, .sliderMin = 6, .sliderMax = 96, .unit = "px"});
}

// The face and the paragraph shaped with it.
struct ParagraphView::LoadedFont {
    explicit LoadedFont(std::unique_ptr<text::LoadedFace> loaded)
        : face(std::move(loaded)),
          paragraph(std::u16string(readmeParagraph), face->shaper(), face->unitsPerEm()) {}

    std::unique_ptr<text::LoadedFace> face;
    text::Paragraph paragraph;
};

std::unique_ptr<ParagraphView::LoadedFont>
ParagraphView::loadFont(const std::optional<platform::SystemFontFace>& face) {
    if (!face) {
        return nullptr;
    }
    std::unique_ptr<text::LoadedFace> loaded = text::LoadedFace::open(mapFontFile(*face), face->faceIndex, 0);
    return loaded ? std::make_unique<LoadedFont>(std::move(loaded)) : nullptr;
}

ParagraphView::ParagraphView(const std::optional<platform::SystemFontFace>& face, const ParagraphSettings& settings,
                             const text::TextSettings& textSettings)
    : settings(settings), font(loadFont(face)),
      cache(static_cast<std::uint64_t>(std::max<std::int64_t>(textSettings.glyphCacheKilobytes, 0)) * 1024),
      gamma(textSettings.gamma, textSettings.contrast) {}

ParagraphView::~ParagraphView() = default;

bool ParagraphView::sizeChanged() const {
    return font != nullptr && static_cast<float>(settings.size) != filledSize;
}

void ParagraphView::draw(base::PixelBuffer& buffer, base::Pixel color) {
    if (!font) {
        return;
    }
    const auto size = static_cast<float>(settings.size);
    const auto width = static_cast<float>(std::max(0, buffer.width() - 2 * margin));
    if (size != filledSize || width != filledWidth) {
        font->paragraph.fill(width, size, lines);
        filledSize = size;
        filledWidth = width;
    }
    text::drawParagraph(buffer, font->paragraph, lines, font->face->drawn(), {.pixelSize = size, .color = color},
                        margin, margin, cache, gamma);
}

} // namespace app
