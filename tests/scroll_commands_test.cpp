#include "test.h"

#include "ahem_font_files.h"

#include "app/appearance.h"
#include "app/page_view.h"
#include "app/picture.h"
#include "app/scroll_commands.h"
#include "app/scroll_settings.h"
#include "base/pixel_buffer.h"
#include "core/command_registry.h"
#include "css/style_settings.h"
#include "dom/document.h"
#include "html/tree_builder.h"
#include "paint/raster.h"
#include "platform/window.h"
#include "text/text_settings.h"

#include <memory>
#include <string>
#include <string_view>

// Scrolling by command (docs/research/SCROLLING.md), what keys and the wheel turn into. Pages in Ahem in a hidden 320
// by 200 window: paragraph k's X is wholly black on rows 17 + 32k to 31 + 32k.

namespace {

constexpr base::Pixel white = base::rgb(0xFF, 0xFF, 0xFF);
constexpr base::Pixel black = base::rgb(0, 0, 0);

// Twenty paragraphs of one X: the root ends at 32 × 20 + 16 = 656, so the window scrolls down to 456.
std::u16string twentyParagraphs() {
    std::u16string markup;
    for (int index = 0; index < 20; ++index) {
        markup += u"<p>X</p>";
    }
    return markup;
}

// A pre of 100 Ahem characters at 13 px from body's 8, 1308 wide: the window scrolls across to 988.
std::u16string widePre() {
    return u"<pre>" + std::u16string(100, u'X') + u"</pre>";
}

// A page shown in a hidden window with the scroll commands, as the browser has them; no page for empty markup.
struct Scrolling {
    explicit Scrolling(std::u16string_view markup) {
        if (!markup.empty()) {
            auto document = std::make_unique<dom::Document>();
            html::parseDocument(markup, *document, false);
            picture.showPage(std::move(document));
        }
        picture.showWhole();
        app::addScrollCommands(registry, picture, settings);
    }

    // The command's reply text, checking it worked.
    std::string run(std::string_view line) {
        const core::CommandReply reply = registry.execute(line);
        CHECK(reply.ok);
        return reply.text;
    }

    bool fails(std::string_view line) {
        return !registry.execute(line).ok;
    }

    platform::Window window{{.title = "Ocelot test", .width = 320, .height = 200, .hidden = true}};
    app::AppearanceSettings appearance;
    css::StyleSettings styleSettings;
    text::TextSettings textSettings;
    app::ScrollSettings settings;
    test::AhemFontFiles fontFiles;
    app::PageView page{nullptr, styleSettings, appearance.colorScheme, fontFiles, textSettings};
    app::Picture picture{window, appearance, page};
    core::CommandRegistry registry;
};

} // namespace

// scroll-to moves the window's picture: row 20 shows the first X, then, scrolled to 116, page row 136, white between
// the third X (ending at 127) and the fourth (from 145).
TEST(scrollToMovesTheWindowsPicture) {
    Scrolling scrolling(twentyParagraphs());
    CHECK_EQUAL(scrolling.window.shownPixel(8, 20), black);
    CHECK_EQUAL(scrolling.run("scroll-to 0 116"), std::string("Scrolled to 0, 116"));
    CHECK(scrolling.picture.showChanges());
    CHECK_EQUAL(scrolling.window.shownPixel(8, 20), white);
    CHECK_EQUAL(scrolling.window.shownPixel(8, 30), black);
}

// As far as it goes: the reply says where it stopped.
TEST(scrollToStopsAtThePagesEdges) {
    Scrolling scrolling(twentyParagraphs());
    CHECK_EQUAL(scrolling.run("scroll-to 5 9999"), std::string("Scrolled to 0, 456"));
    CHECK_EQUAL(scrolling.run("scroll-to -5 -9999"), std::string("Scrolled to 0, 0"));
    CHECK_EQUAL(scrolling.run("scroll-to 0 99999999999999999"), std::string("Scrolled to 0, 456"));
    CHECK_EQUAL(scrolling.run("scroll-to 0 -99999999999999999999"), std::string("Scrolled to 0, 0"));
    CHECK_EQUAL(scrolling.run("scroll-to 0 99999999999999999999"), std::string("Scrolled to 0, 456"));
}

TEST(scrollByMovesFromWhereItIs) {
    Scrolling scrolling(twentyParagraphs());
    CHECK_EQUAL(scrolling.run("scroll-by 0 30"), std::string("Scrolled to 0, 30"));
    CHECK_EQUAL(scrolling.run("scroll-by 0 30"), std::string("Scrolled to 0, 60"));
    CHECK_EQUAL(scrolling.run("scroll-by 0 -100"), std::string("Scrolled to 0, 0"));
    CHECK_EQUAL(scrolling.run("scroll-by 0 -99999999999999999"), std::string("Scrolled to 0, 0"));
}

// A line is the settings' step, read at each run.
TEST(scrollMovesALine) {
    Scrolling scrolling(twentyParagraphs());
    CHECK_EQUAL(scrolling.run("scroll down line"), std::string("Scrolled to 0, 40"));
    scrolling.settings.lineStep = 25;
    CHECK_EQUAL(scrolling.run("scroll down line"), std::string("Scrolled to 0, 65"));
    CHECK_EQUAL(scrolling.run("scroll up line"), std::string("Scrolled to 0, 40"));
}

// A page is the settings' share of the window's height: 0.875 × 200 = 175; 0.1 × 200 = 20.
TEST(scrollMovesAPage) {
    Scrolling scrolling(twentyParagraphs());
    CHECK_EQUAL(scrolling.run("scroll down page"), std::string("Scrolled to 0, 175"));
    CHECK_EQUAL(scrolling.run("scroll down page"), std::string("Scrolled to 0, 350"));
    scrolling.settings.pageShare = 0.1;
    CHECK_EQUAL(scrolling.run("scroll up page"), std::string("Scrolled to 0, 330"));
}

TEST(scrollGoesToTheDocumentsEnds) {
    Scrolling scrolling(twentyParagraphs());
    CHECK_EQUAL(scrolling.run("scroll down document"), std::string("Scrolled to 0, 456"));
    CHECK_EQUAL(scrolling.run("scroll up document"), std::string("Scrolled to 0, 0"));
}

// Across, a page is a share of the window's width: 0.875 × 320 = 280. Nothing to go down to.
TEST(scrollMovesAcross) {
    Scrolling scrolling(widePre());
    CHECK_EQUAL(scrolling.run("scroll right line"), std::string("Scrolled to 40, 0"));
    CHECK_EQUAL(scrolling.run("scroll right page"), std::string("Scrolled to 320, 0"));
    CHECK_EQUAL(scrolling.run("scroll right document"), std::string("Scrolled to 988, 0"));
    CHECK_EQUAL(scrolling.run("scroll left line"), std::string("Scrolled to 948, 0"));
    CHECK_EQUAL(scrolling.run("scroll left page"), std::string("Scrolled to 668, 0"));
    CHECK_EQUAL(scrolling.run("scroll down page"), std::string("Scrolled to 668, 0"));
}

TEST(scrollCommandsRefuseWrongArguments) {
    Scrolling scrolling(twentyParagraphs());
    CHECK(scrolling.fails("scroll-to 1"));
    CHECK(scrolling.fails("scroll-to 1 2 3"));
    CHECK(scrolling.fails("scroll-to a 2"));
    CHECK(scrolling.fails("scroll-to 1.5 2"));
    CHECK(scrolling.fails("scroll-by 1"));
    CHECK(scrolling.fails("scroll-by 1 2x"));
    CHECK(scrolling.fails("scroll down"));
    CHECK(scrolling.fails("scroll sideways line"));
    CHECK(scrolling.fails("scroll down far"));
    CHECK(scrolling.picture.scrollPosition() == paint::PageOrigin{});
}

// Without a page there is nothing to scroll, and the commands say so.
TEST(scrollCommandsNeedAPage) {
    Scrolling scrolling(u"");
    CHECK(scrolling.fails("scroll-to 0 10"));
    CHECK(scrolling.fails("scroll-by 0 10"));
    CHECK(scrolling.fails("scroll down line"));
}
