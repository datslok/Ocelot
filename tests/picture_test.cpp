#include "font_dump.h"
#include "test.h"

#include "app/appearance.h"
#include "app/paragraph_view.h"
#include "app/picture.h"
#include "base/pixel_buffer.h"
#include "platform/system_fonts.h"
#include "platform/window.h"
#include "text/text_settings.h"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace {

platform::WindowOptions hiddenWindow() {
    return {.title = "Ocelot test", .width = 320, .height = 200, .hidden = true};
}

constexpr base::Pixel dark = base::rgb(0x12, 0x12, 0x12);
constexpr base::Pixel white = base::rgb(0xFF, 0xFF, 0xFF);

const app::ParagraphSettings paragraphSettings;
const text::TextSettings textSettings;

// No font: the canvas alone, as on a machine without Segoe UI.
app::ParagraphView noParagraph() {
    return app::ParagraphView(std::nullopt, paragraphSettings, textSettings);
}

platform::SystemFontFace dejaVuFace() {
    return {.path = std::filesystem::path(OCELOT_SOURCE_DIR) / test::dejaVuSans.fontPath};
}

// Whether any pixel of the box shows other than the colour.
bool showsOtherThan(const platform::Window& window, base::Rect box, base::Pixel color) {
    for (std::int32_t y = box.y; y < box.y + box.height; ++y) {
        for (std::int32_t x = box.x; x < box.x + box.width; ++x) {
            if (window.shownPixel(x, y) != color) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

TEST(pictureShowsTheSchemesCanvasWhole) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    app::ParagraphView paragraph = noParagraph();
    app::Picture picture(window, appearance, paragraph);
    picture.showWhole();
    CHECK_EQUAL(picture.pixels().width(), 320);
    CHECK_EQUAL(window.shownPixel(0, 0), dark);
    CHECK_EQUAL(window.shownPixel(319, 199), dark);
}

TEST(pictureFollowsTheWindowsSize) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    app::ParagraphView paragraph = noParagraph();
    app::Picture picture(window, appearance, paragraph);
    picture.showWhole();
    window.setSize(400, 300);
    picture.showWhole();
    CHECK_EQUAL(picture.pixels().width(), 400);
    CHECK_EQUAL(picture.pixels().height(), 300);
    CHECK_EQUAL(window.shownPixel(399, 299), dark);
}

// The scheme is a live setting: a change is painted at the next showChanges, and nothing else is.
TEST(pictureRepaintsWhenTheSchemeChanges) {
    platform::Window window(hiddenWindow());
    app::AppearanceSettings appearance;
    app::ParagraphView paragraph = noParagraph();
    app::Picture picture(window, appearance, paragraph);
    picture.showWhole();
    CHECK(!picture.showChanges());
    appearance.colorScheme = app::ColorScheme::light;
    CHECK(picture.showChanges());
    CHECK_EQUAL(window.shownPixel(100, 100), white);
    CHECK(!picture.showChanges());
}

// The paragraph in CanvasText from (8, 8): text in its first line, nothing above it or in the right margin. The left
// margin may hold ink: a line starting "JavaScript" has J's hook left of its pen, as glyphs overhang in browsers.
TEST(pictureShowsTheParagraph) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    app::ParagraphView paragraph(dejaVuFace(), paragraphSettings, textSettings);
    app::Picture picture(window, appearance, paragraph);
    picture.showWhole();
    CHECK(showsOtherThan(window, {.x = 8, .y = 8, .width = 304, .height = 19}, dark));
    CHECK(!showsOtherThan(window, {.x = 0, .y = 0, .width = 320, .height = 8}, dark));
    CHECK(!showsOtherThan(window, {.x = 312, .y = 0, .width = 8, .height = 200}, dark));
}

// paragraph.size is live: a change is painted at the next showChanges, and nothing else is.
TEST(pictureRepaintsWhenTheParagraphSizeChanges) {
    platform::Window window(hiddenWindow());
    const app::AppearanceSettings appearance;
    app::ParagraphSettings settings;
    app::ParagraphView paragraph(dejaVuFace(), settings, textSettings);
    app::Picture picture(window, appearance, paragraph);
    picture.showWhole();
    CHECK(!picture.showChanges());
    const std::size_t lines = paragraph.lineCount();
    settings.size = 24;
    CHECK(picture.showChanges());
    CHECK(paragraph.lineCount() > lines);
    CHECK(!picture.showChanges());
}
