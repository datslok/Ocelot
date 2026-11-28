#include "app/paragraph_view.h"

#include "base/byte_view.h"
#include "platform/mapped_file.h"
#include "text/draw_text.h"
#include "text/font.h"
#include "text/glyph_data.h"
#include "text/line_metrics.h"
#include "text/lookup_plan.h"
#include "text/shaper.h"
#include "text/table_directory.h"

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

// The face and everything read from it, kept in one place: the font, glyphs and shaper view the mapped file, and the
// drawn face the glyphs.
struct ParagraphView::LoadedFont {
    LoadedFont(platform::MappedFile mapped, const text::Font& opened, text::GlyphData glyphData,
               text::Shaper latinShaper)
        : file(std::move(mapped)), font(opened), glyphs(std::move(glyphData)), shaper(std::move(latinShaper)),
          paragraph(std::u16string(readmeParagraph), shaper, font.head.unitsPerEm),
          face{.id = 0,
               .glyphs = glyphs,
               .unitsPerEm = font.head.unitsPerEm,
               .lineMetrics = text::fontLineMetrics(font)} {}

    platform::MappedFile file;
    text::Font font;
    text::GlyphData glyphs;
    text::Shaper shaper;
    text::Paragraph paragraph;
    text::DrawnFace face;
};

// The page has no language yet, so the script's default language system, as HarfBuzz with none given.
std::unique_ptr<ParagraphView::LoadedFont>
ParagraphView::loadFont(const std::optional<platform::SystemFontFace>& face) {
    if (!face) {
        return nullptr;
    }
    auto file = platform::MappedFile::open(face->path);
    if (!file) {
        return nullptr;
    }
    const auto font = text::openFont(base::ByteView(file->bytes()), face->faceIndex);
    if (!font) {
        return nullptr;
    }
    auto glyphs = text::GlyphData::read(*font);
    auto shaper = text::Shaper::read(*font, text::tagOf("latn"), 0, text::latinSubstitutionFeatures);
    if (!glyphs || !shaper) {
        return nullptr;
    }
    // The mapping stays where it is when its owner moves, so what views it stays valid.
    return std::make_unique<ParagraphView::LoadedFont>(std::move(*file), *font, std::move(*glyphs), std::move(*shaper));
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
    text::drawParagraph(buffer, font->paragraph, lines, font->face, {.pixelSize = size, .color = color}, margin, margin,
                        cache, gamma);
}

} // namespace app
