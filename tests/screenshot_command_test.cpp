#include "ahem_font_files.h"
#include "temp_folder.h"
#include "test.h"

#include "app/appearance.h"
#include "app/page_view.h"
#include "app/picture.h"
#include "app/screenshot_command.h"
#include "core/command_registry.h"
#include "css/style_settings.h"
#include "platform/window.h"
#include "text/text_settings.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

platform::WindowOptions hiddenWindow() {
    return {.title = "Ocelot test", .width = 320, .height = 200, .hidden = true};
}

std::vector<std::uint8_t> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// A hidden window, its picture and the command, as the browser has them.
struct Shooting {
    platform::Window window{hiddenWindow()};
    app::AppearanceSettings appearance;
    css::StyleSettings styleSettings;
    text::TextSettings textSettings;
    test::AhemFontFiles fontFiles;
    // No page, so the canvas alone, which the checks below read.
    app::PageView page{nullptr, styleSettings, appearance.colorScheme, fontFiles, textSettings};
    app::Picture picture{window, appearance, page};
    core::CommandRegistry registry;
    test::TempFolder folder{"ocelot-screenshot-test"};

    Shooting() {
        picture.showWhole();
        app::addScreenshotCommand(registry, picture);
    }
};

} // namespace

// The file is the picture as a PNG: 320 by 200 in the header, and the dark canvas in the first pixel's bytes.
TEST(screenshotSavesThePictureAsAPng) {
    Shooting shooting;
    const std::string path = (shooting.folder.path / "shot.png").string();
    const core::CommandReply reply = shooting.registry.execute("screenshot \"" + path + "\"");
    CHECK(reply.ok);
    CHECK_EQUAL(reply.text, "Saved 320x200 to " + path);
    const std::vector<std::uint8_t> png = readFile(path);
    REQUIRE(png.size() > 60);
    CHECK_EQUAL(png[1], 'P');
    CHECK_EQUAL(png[19], 320 & 0xFF);
    CHECK_EQUAL(png[18], 320 >> 8);
    CHECK_EQUAL(png[23], 200);
    // The first row starts after the zlib header (2) and the block header (5) inside IDAT's data at 41: its filter
    // byte, then the first pixel.
    CHECK_EQUAL(png[48], 0);
    CHECK_EQUAL(png[49], 0x12);
    CHECK_EQUAL(png[51], 0x12);
}

// A scheme changed by an earlier command in the same batch is painted before the picture is saved.
TEST(screenshotShowsChangesNotYetPainted) {
    Shooting shooting;
    shooting.appearance.colorScheme = css::ColorScheme::light;
    const std::string path = (shooting.folder.path / "light.png").string();
    CHECK(shooting.registry.execute("screenshot \"" + path + "\"").ok);
    const std::vector<std::uint8_t> png = readFile(path);
    REQUIRE(png.size() > 60);
    CHECK_EQUAL(png[49], 0xFF);
}

TEST(screenshotRefusesBadUse) {
    Shooting shooting;
    CHECK_EQUAL(shooting.registry.execute("screenshot").text, "screenshot takes one file name");
    const std::string nowhere = (shooting.folder.path / "missing" / "shot.png").string();
    const core::CommandReply reply = shooting.registry.execute("screenshot \"" + nowhere + "\"");
    CHECK(!reply.ok);
    CHECK_EQUAL(reply.text, "Could not write " + nowhere);
}
