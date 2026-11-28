#include "opened_font.h"
#include "test.h"
#include "test_settings.h"
#include "text_line.h"

#include "base/pixel_buffer.h"
#include "core/settings_file.h"
#include "image/png_writer.h"
#include "platform/system_fonts.h"
#include "text/glyph_cache.h"
#include "text/mask_gamma.h"
#include "text/shaper.h"
#include "text/text_settings.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

// Text in Segoe UI for the eye, not a reference: the font differs between Windows versions. Saved in the build folder
// beside tests/data/eye_text.html, which shows Chrome the same words, sizes and colours. Other gamma and contrast are
// tried with tests.exe --set text.gamma=1.2 eyeText (docs/architecture/testing.md).

namespace {

// Chrome's default 16 px among the sizes pages use most.
constexpr std::uint32_t sizes[] = {12, 13, 14, 16, 20, 24};
constexpr std::u16string_view sample = u"The quick brown fox jumps over the lazy dog. 0123456789";
constexpr int pictureWidth = 720;
constexpr std::int32_t left = 10;

std::string lowered(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Segoe UI's regular face, found through the system font list rather than a Windows path.
std::optional<platform::SystemFontFace> segoeUi() {
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        if (lowered(face.path.filename().string()) == "segoeui.ttf") {
            return face;
        }
    }
    return std::nullopt;
}

std::vector<std::uint8_t> fileBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// The text settings with tests.exe's --set applied.
text::TextSettings eyeSettings() {
    text::TextSettings settings;
    core::applySettings(
        test::testSettings(),
        [&settings](core::SettingsVisitor& visitor) { visitor.group("Text", [&] { text::visit(settings, visitor); }); },
        core::StartupFields::Apply);
    return settings;
}

// Each size a line, spaced by one and a half times its size, as CSS's normal line height roughly is.
int pictureHeight() {
    int height = 0;
    for (std::uint32_t size : sizes) {
        height += static_cast<int>(size * 3 / 2);
    }
    return height + 10;
}

base::PixelBuffer eyePicture(const test::OpenedFont& font, base::Pixel background, base::Pixel color,
                             const text::MaskGamma& gamma) {
    text::GlyphCache cache(1 << 20);
    text::Shaper shaper = font.latinShaper();
    base::PixelBuffer picture(pictureWidth, pictureHeight());
    picture.fill(picture.bounds(), background);
    std::int32_t lineTop = 0;
    for (std::uint32_t size : sizes) {
        const std::int32_t baseline = lineTop + static_cast<std::int32_t>(size * 6 / 5);
        test::drawTextLine(picture, font, shaper, 0, sample, {.pixelSize = static_cast<float>(size), .color = color},
                           left, baseline, cache, gamma);
        lineTop += static_cast<std::int32_t>(size * 3 / 2);
    }
    return picture;
}

void save(const base::PixelBuffer& picture, const std::string& name) {
    const std::filesystem::path folder = std::filesystem::path(OCELOT_BINARY_DIR) / "eye";
    std::filesystem::create_directories(folder);
    const std::vector<std::uint8_t> png = image::encodePng(picture);
    std::ofstream file(folder / name, std::ios::binary);
    file.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
}

// Pixels unlike the background: text was drawn.
bool anythingDrawn(const base::PixelBuffer& picture, base::Pixel background) {
    for (int y = 0; y < picture.height(); ++y) {
        for (base::Pixel pixel : picture.row(y)) {
            if (pixel != background) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

TEST(eyeTextSettingsTakeSetOptions) {
    const std::vector<core::SettingEntry> before = test::testSettings();
    test::setTestSettings({core::parseSetOption("text.gamma=1.2"), core::parseSetOption("text.contrast=0.5")});
    const text::TextSettings settings = eyeSettings();
    test::setTestSettings(before);
    CHECK_EQUAL(settings.gamma, 1.2);
    CHECK_EQUAL(settings.contrast, 0.5);
}

// Skipped where Segoe UI is not installed: nothing to look at there.
TEST(eyeTextSegoeUi) {
    const auto face = segoeUi();
    if (!face) {
        return;
    }
    const test::OpenedFont font(fileBytes(face->path), face->faceIndex);
    const text::TextSettings settings = eyeSettings();
    const text::MaskGamma gamma(settings.gamma, settings.contrast);
    const base::Pixel dark = base::rgb(0x12, 0x12, 0x12);
    const base::Pixel white = base::rgb(255, 255, 255);
    const base::PixelBuffer lightOnDark = eyePicture(font, dark, base::rgb(0xE8, 0xE8, 0xE8), gamma);
    const base::PixelBuffer darkOnLight = eyePicture(font, white, base::rgb(0, 0, 0), gamma);
    CHECK(anythingDrawn(lightOnDark, dark));
    CHECK(anythingDrawn(darkOnLight, white));
    save(lightOnDark, "segoe_ui_light_on_dark.png");
    save(darkOnLight, "segoe_ui_dark_on_light.png");
}
