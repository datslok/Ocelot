#include "ahem_font_files.h"
#include "temp_folder.h"
#include "test.h"

#include "app/appearance.h"
#include "app/page_file.h"
#include "app/page_view.h"
#include "app/picture.h"
#include "app/view_source_command.h"
#include "core/command_registry.h"
#include "css/style_settings.h"
#include "dom/document.h"
#include "html/html_settings.h"
#include "platform/window.h"
#include "text/text_settings.h"

#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>

// view-source: the window toggles between a page and its source, the file read again each time
// (docs/research/VIEW_SOURCE.md).

namespace {

platform::WindowOptions hiddenWindow() {
    return {.title = "Ocelot test", .width = 320, .height = 200, .hidden = true};
}

// A saved page shown in a hidden window, and the command, as the browser has them.
struct Viewing {
    explicit Viewing(bool withPage = true) {
        std::ofstream(path, std::ios::binary) << "<p>X</p>";
        std::optional<std::string> address;
        if (withPage) {
            address = path.string();
            auto document = std::make_unique<dom::Document>();
            REQUIRE(!app::readPage(*address, htmlSettings, *document));
            picture.showPage(std::move(document));
        }
        picture.showWhole();
        app::addViewSourceCommand(registry, picture, address, htmlSettings);
    }

    bool showsSource() const {
        return page.shownDocument() != nullptr && page.shownDocument()->isViewSource();
    }

    test::TempFolder folder{"ocelot-view-source-test"};
    std::filesystem::path path = folder.path / "page.html";
    platform::Window window{hiddenWindow()};
    app::AppearanceSettings appearance;
    css::StyleSettings styleSettings;
    text::TextSettings textSettings;
    html::HtmlSettings htmlSettings;
    test::AhemFontFiles fontFiles;
    app::PageView page{nullptr, styleSettings, appearance.colorScheme, fontFiles, textSettings};
    app::Picture picture{window, appearance, page};
    core::CommandRegistry registry;
};

} // namespace

TEST(viewSourceShowsThePagesSource) {
    Viewing viewing;
    const core::CommandReply reply = viewing.registry.execute("view-source");
    CHECK(reply.ok);
    CHECK_EQUAL(reply.text, "Showing view-source:" + viewing.path.string());
    CHECK(viewing.showsSource());
}

TEST(viewSourceAgainShowsThePage) {
    Viewing viewing;
    CHECK(viewing.registry.execute("view-source").ok);
    const core::CommandReply reply = viewing.registry.execute("view-source");
    CHECK(reply.ok);
    CHECK_EQUAL(reply.text, "Showing " + viewing.path.string());
    REQUIRE(viewing.page.shownDocument() != nullptr);
    CHECK(!viewing.showsSource());
}

// The new document is painted whole, and the next showChanges presents it.
TEST(viewSourcePaintsTheNewDocument) {
    Viewing viewing;
    CHECK(!viewing.picture.showChanges());
    CHECK(viewing.registry.execute("view-source").ok);
    CHECK(viewing.picture.showChanges());
}

// A file gone since keeps what is shown, and says why.
TEST(viewSourceKeepsThePageWhenTheFileIsGone) {
    Viewing viewing;
    std::filesystem::remove(viewing.path);
    const core::CommandReply reply = viewing.registry.execute("view-source");
    CHECK(!reply.ok);
    CHECK(reply.text.starts_with("Could not read "));
    REQUIRE(viewing.page.shownDocument() != nullptr);
    CHECK(!viewing.showsSource());
}

TEST(viewSourceNeedsAPage) {
    Viewing viewing(false);
    const core::CommandReply reply = viewing.registry.execute("view-source");
    CHECK(!reply.ok);
    CHECK_EQUAL(reply.text, "No page is shown");
}

TEST(viewSourceTakesNothing) {
    Viewing viewing;
    const core::CommandReply reply = viewing.registry.execute("view-source now");
    CHECK(!reply.ok);
    CHECK_EQUAL(reply.text, "view-source takes nothing");
    CHECK(!viewing.showsSource());
}
