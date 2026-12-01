#include "temp_folder.h"
#include "test.h"

#include "ahem_font_files.h"
#include "app/browser_settings.h"
#include "app/headless.h"
#include "base/pixel_buffer.h"
#include "png_reader.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// --headless <file> --dump dom|layout|png <out> (docs/research/HEADLESS_DOM.md, FIRST_LAYOUT.md): a saved page's DOM
// written in html5lib's tree format or its boxes as layout::printBoxTree, and each way it can fail, named.

namespace {

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void writeBytes(const std::filesystem::path& path, std::string_view bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

std::string pathText(const std::filesystem::path& path) {
    return path.string();
}

app::HeadlessRun domDump(const std::filesystem::path& page, const std::filesystem::path& out) {
    return {.page = pathText(page), .dump = app::DumpKind::dom, .out = pathText(out)};
}

} // namespace

// A page using the parser's harder rules, its tree written by hand from the spec: the adoption agency, foster
// parenting, noscript without scripting, SVG, a template, text after </body>; no encoding declared, so read as UTF-8.
TEST(headlessDumpsASavedPagesTree) {
    const test::TempFolder folder("ocelot-headless-test");
    const std::filesystem::path out = folder.path / "page.dom.txt";
    const std::filesystem::path page = std::filesystem::path(OCELOT_SOURCE_DIR) / "tests/data/headless_page.html";
    CHECK(!app::dumpPage(domDump(page, out), {}).has_value());
    CHECK_EQUAL(readFile(out), test::readSourceFile("tests/data/headless_page.dom.txt"));
}

// The same page's boxes laid out in Ahem, written by hand from HTML's default rules, CSS 2.1's box generation and
// block and line layout: hidden elements left out, inline runs beside blocks in anonymous blocks, white space between
// blocks dropped, a paragraph inside noscript between lines, a block of collapsed spaces alone collapsing through.
TEST(headlessDumpsASavedPagesBoxes) {
    const test::TempFolder folder("ocelot-headless-test");
    const std::filesystem::path out = folder.path / "page.layout.txt";
    const std::filesystem::path page = std::filesystem::path(OCELOT_SOURCE_DIR) / "tests/data/headless_page.html";
    const app::HeadlessRun run{.page = pathText(page), .dump = app::DumpKind::layout, .out = pathText(out)};
    test::AhemFontFiles ahem;
    CHECK(!app::dumpPage(run, {}, ahem).has_value());
    CHECK_EQUAL(readFile(out), test::readSourceFile("tests/data/headless_page.layout.txt"));
}

// An empty file is a document still: the tree builder implies html, head and body.
TEST(headlessDumpsAnEmptyFile) {
    const test::TempFolder folder("ocelot-headless-test");
    writeBytes(folder.path / "empty.html", "");
    CHECK(!app::dumpPage(domDump(folder.path / "empty.html", folder.path / "out.txt"), {}).has_value());
    CHECK_EQUAL(readFile(folder.path / "out.txt"), "| <html>\n|   <head>\n|   <body>\n");
}

// A page that is not valid UTF-8 and declares nothing gets html.fallbackEncoding: 0xE9 is U+0439 in windows-1251.
TEST(headlessUsesTheFallbackSetting) {
    const test::TempFolder folder("ocelot-headless-test");
    writeBytes(folder.path / "page.html", "\xE9");
    app::BrowserSettings settings;
    settings.html.fallbackEncoding = encoding::Encoding::windows1251;
    CHECK(!app::dumpPage(domDump(folder.path / "page.html", folder.path / "out.txt"), settings).has_value());
    CHECK_EQUAL(readFile(folder.path / "out.txt"), "| <html>\n|   <head>\n|   <body>\n|     \"\xD0\xB9\"\n");
}

TEST(headlessNamesAFileItCannotRead) {
    const test::TempFolder folder("ocelot-headless-test");
    const std::filesystem::path missing = folder.path / "missing.html";
    const std::optional<std::string> error = app::dumpPage(domDump(missing, folder.path / "out.txt"), {});
    CHECK_EQUAL(error.value_or(""), "Could not read " + pathText(missing) + ": not found");
    CHECK(!std::filesystem::exists(folder.path / "out.txt"));
}

TEST(headlessNamesAFileItCannotWrite) {
    const test::TempFolder folder("ocelot-headless-test");
    writeBytes(folder.path / "page.html", "<p>x");
    const std::filesystem::path out = folder.path / "no folder" / "out.txt";
    const std::optional<std::string> error = app::dumpPage(domDump(folder.path / "page.html", out), {});
    CHECK_EQUAL(error.value_or(""), "Could not write " + pathText(out));
}

// XHTML needs an XML parser, which Ocelot does not have yet: refused rather than parsed as HTML, in any case.
TEST(headlessRefusesXml) {
    const test::TempFolder folder("ocelot-headless-test");
    for (const char* name : {"page.xhtml", "page.XHT", "page.xml"}) {
        writeBytes(folder.path / name, "<p>x");
        const std::optional<std::string> error =
            app::dumpPage(domDump(folder.path / name, folder.path / "out.txt"), {});
        CHECK_EQUAL(error.value_or(""), pathText(folder.path / name) + " is XML, and Ocelot has no XML parser yet");
    }
    CHECK(!std::filesystem::exists(folder.path / "out.txt"));
}

// view-source:<file> (docs/research/VIEW_SOURCE.md): the file's text decoded as parsing decodes it, here by its meta,
// in a pre; the scheme in any case, as URL schemes are.
TEST(headlessDumpsAPagesSource) {
    const test::TempFolder folder("ocelot-headless-test");
    writeBytes(folder.path / "page.html", "<meta charset=windows-1251><p>\xE9</p>\n");
    for (const char* scheme : {"view-source:", "VIEW-Source:"}) {
        const app::HeadlessRun run = domDump(scheme + pathText(folder.path / "page.html"), folder.path / "out.txt");
        CHECK(!app::dumpPage(run, {}).has_value());
        CHECK_EQUAL(readFile(folder.path / "out.txt"), R"(| <html>
|   <head>
|     <meta>
|       content="light dark"
|       name="color-scheme"
|   <body>
|     <pre>
|       "<meta charset=windows-1251><p>)" "\xD0\xB9" R"(</p>
"
)");
    }
}

// The file it cannot read is named without the scheme, and view-source of XML is refused as XML is.
TEST(headlessNamesASourceItCannotRead) {
    const test::TempFolder folder("ocelot-headless-test");
    const std::filesystem::path missing = folder.path / "missing.html";
    const std::optional<std::string> error =
        app::dumpPage(domDump("view-source:" + pathText(missing), folder.path / "out.txt"), {});
    CHECK_EQUAL(error.value_or(""), "Could not read " + pathText(missing) + ": not found");
    writeBytes(folder.path / "page.xml", "<p>x");
    const std::optional<std::string> xml =
        app::dumpPage(domDump("view-source:" + pathText(folder.path / "page.xml"), folder.path / "out.txt"), {});
    CHECK_EQUAL(xml.value_or(""), pathText(folder.path / "page.xml") + " is XML, and Ocelot has no XML parser yet");
}

namespace {

// A picture --dump png wrote, read back; empty when it is not one of ours.
base::PixelBuffer readPicture(const std::filesystem::path& path) {
    const std::string bytes = readFile(path);
    const std::vector<std::uint8_t> file(bytes.begin(), bytes.end());
    return test::readOurPng(file).value_or(base::PixelBuffer());
}

constexpr base::Pixel white = base::rgb(0xFF, 0xFF, 0xFF);
constexpr base::Pixel black = base::rgb(0, 0, 0);
constexpr base::Pixel darkCanvas = base::rgb(0x12, 0x12, 0x12);

} // namespace

// --dump png (docs/research/REFTESTS.md): the 800 by 600 viewport painted as the window paints it. The saved page
// declares no scheme, so it is light for the dark default; "No script"'s N is Ahem's 16 px square at body's (8,16).
TEST(headlessPaintsAPageAsAPng) {
    const test::TempFolder folder("ocelot-headless-test");
    const std::filesystem::path out = folder.path / "page.png";
    const std::filesystem::path page = std::filesystem::path(OCELOT_SOURCE_DIR) / "tests/data/headless_page.html";
    const app::HeadlessRun run{.page = pathText(page), .dump = app::DumpKind::png, .out = pathText(out)};
    test::AhemFontFiles ahem;
    CHECK(!app::dumpPage(run, {}, ahem).has_value());
    const base::PixelBuffer picture = readPicture(out);
    REQUIRE(picture.width() == 800 && picture.height() == 600);
    CHECK_EQUAL(picture.pixel(4, 4), white);
    CHECK_EQUAL(picture.pixel(16, 24), black);
    CHECK_EQUAL(picture.pixel(16, 10), white);
    CHECK_EQUAL(picture.pixel(799, 599), white);
}

// A page's source supports both schemes, so it takes the user's: the dark default's canvas.
TEST(headlessPaintsASourceInTheUsersScheme) {
    const test::TempFolder folder("ocelot-headless-test");
    writeBytes(folder.path / "page.html", "<p>x</p>");
    const app::HeadlessRun run{.page = "view-source:" + pathText(folder.path / "page.html"),
                               .dump = app::DumpKind::png,
                               .out = pathText(folder.path / "source.png")};
    test::AhemFontFiles ahem;
    CHECK(!app::dumpPage(run, {}, ahem).has_value());
    const base::PixelBuffer picture = readPicture(folder.path / "source.png");
    REQUIRE(picture.width() == 800 && picture.height() == 600);
    CHECK_EQUAL(picture.pixel(4, 4), darkCanvas);
    CHECK_EQUAL(picture.pixel(799, 599), darkCanvas);
}
