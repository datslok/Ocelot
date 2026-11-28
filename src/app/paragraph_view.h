#pragma once

#include "base/pixel_buffer.h"
#include "core/settings_visitor.h"
#include "platform/system_fonts.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"
#include "text/paragraph.h"
#include "text/text_settings.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace app {

struct ParagraphSettings {
    // CSS's `medium`, every browser's default font size.
    double size = 16;
};

void visit(ParagraphSettings& settings, core::SettingsVisitor& visitor);

/*
 * Phase 1's milestone until pages paint (phase 3): README's first paragraph in one font, wrapped to the buffer less
 * 8 px each side (CSS's default `body` margin), drawn from 8 px down. Shaped once; refilled only when the buffer's
 * width or paragraph.size changes, then drawn whole. The settings must outlive it.
 */
class ParagraphView {
public:
    // The face, mapped and opened; none, or one that does not open or shape (a CFF font), leaves the view empty,
    // drawing nothing. The glyph cache's budget, gamma and contrast are the text settings' at the start.
    ParagraphView(const std::optional<platform::SystemFontFace>& face, const ParagraphSettings& settings,
                  const text::TextSettings& textSettings);
    ~ParagraphView();

    // Whether paragraph.size changed since the last draw.
    bool sizeChanged() const;

    // The paragraph over what the buffer holds, in the colour.
    void draw(base::PixelBuffer& buffer, base::Pixel color);

    bool empty() const {
        return font == nullptr;
    }

    std::size_t lineCount() const {
        return lines.size();
    }

private:
    struct LoadedFont;

    static std::unique_ptr<LoadedFont> loadFont(const std::optional<platform::SystemFontFace>& face);

    const ParagraphSettings& settings;
    std::unique_ptr<LoadedFont> font;
    text::GlyphCache cache;
    text::MaskGamma gamma;
    std::vector<text::ParagraphLine> lines;
    // What the lines were filled for; a size of 0 before the first fill.
    float filledWidth = 0;
    float filledSize = 0;
};

} // namespace app
