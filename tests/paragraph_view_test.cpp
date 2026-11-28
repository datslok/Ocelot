#include "font_dump.h"
#include "reference_picture.h"
#include "test.h"

#include "app/paragraph_view.h"
#include "base/pixel_buffer.h"
#include "platform/system_fonts.h"
#include "text/text_settings.h"

#include <filesystem>
#include <optional>

// The window's paragraph, on DejaVu Sans so its pictures are the same on every machine.

namespace {

const base::Pixel black = base::rgb(0, 0, 0);
const base::Pixel white = base::rgb(255, 255, 255);

platform::SystemFontFace dejaVuFace() {
    return {.path = std::filesystem::path(OCELOT_SOURCE_DIR) / test::dejaVuSans.fontPath};
}

base::PixelBuffer blackPicture(int width, int height) {
    base::PixelBuffer picture(width, height);
    picture.fill(picture.bounds(), black);
    return picture;
}

} // namespace

// 316 px less 8 px margins is the 300 px the paragraph reference was filled to, drawn from (8, 8): the same picture.
TEST(paragraphViewDrawsTheReferenceParagraph) {
    const app::ParagraphSettings settings;
    const text::TextSettings textSettings;
    app::ParagraphView view(dejaVuFace(), settings, textSettings);
    REQUIRE(!view.empty());
    base::PixelBuffer picture = blackPicture(316, 6 * 19 + 16);
    view.draw(picture, white);
    CHECK_EQUAL(view.lineCount(), 6u);
    CHECK_REFERENCE(picture, "paragraph");
}

// A narrower buffer refills to more lines; the same width again keeps them.
TEST(paragraphViewRefillsToTheWidth) {
    const app::ParagraphSettings settings;
    const text::TextSettings textSettings;
    app::ParagraphView view(dejaVuFace(), settings, textSettings);
    base::PixelBuffer wide = blackPicture(316, 200);
    view.draw(wide, white);
    base::PixelBuffer narrow = blackPicture(166, 200);
    view.draw(narrow, white);
    CHECK(view.lineCount() > 6u);
    view.draw(wide, white);
    CHECK_EQUAL(view.lineCount(), 6u);
}

// paragraph.size is live: a change shows until the next draw, which fills at the new size.
TEST(paragraphViewFollowsTheSize) {
    app::ParagraphSettings settings;
    const text::TextSettings textSettings;
    app::ParagraphView view(dejaVuFace(), settings, textSettings);
    CHECK(view.sizeChanged());
    base::PixelBuffer picture = blackPicture(316, 200);
    view.draw(picture, white);
    CHECK(!view.sizeChanged());
    settings.size = 32;
    CHECK(view.sizeChanged());
    view.draw(picture, white);
    CHECK(!view.sizeChanged());
    CHECK(view.lineCount() > 6u);
}

// No face, or a file that is not there: an empty view that draws nothing and never asks to.
TEST(paragraphViewWithoutAFontDrawsNothing) {
    const app::ParagraphSettings settings;
    const text::TextSettings textSettings;
    for (const auto& face :
         {std::optional<platform::SystemFontFace>{}, std::optional(platform::SystemFontFace{.path = "missing.ttf"})}) {
        app::ParagraphView view(face, settings, textSettings);
        CHECK(view.empty());
        CHECK(!view.sizeChanged());
        base::PixelBuffer picture = blackPicture(100, 100);
        picture.takeDamage();
        view.draw(picture, white);
        CHECK(picture.takeDamage().empty());
        CHECK_EQUAL(view.lineCount(), 0u);
    }
}
