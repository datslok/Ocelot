#include "reference_picture.h"
#include "reftest.h"
#include "test.h"

#include "app/browser_settings.h"
#include "app/system_font_files.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <vector>

// tests/pages/: each page naming references is rendered with them in the system's fonts and compared
// (docs/research/REFTESTS.md). Both pictures come from this machine, so another Windows's fonts cannot fail them.
TEST(pagesLookLikeTheirReferences) {
    const std::filesystem::path folder = std::filesystem::path(OCELOT_SOURCE_DIR) / "tests" / "pages";
    std::vector<std::filesystem::path> pages;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() == ".html") {
            pages.push_back(entry.path());
        }
    }
    // In name order, so failures read the same on every run.
    std::ranges::sort(pages);
    const app::BrowserSettings settings;
    app::SystemFontFiles fonts;
    std::size_t tests = 0;
    for (const std::filesystem::path& page : pages) {
        const test::ReftestResult result =
            test::runReftest(page, settings, fonts, test::repoReferenceFolders().failures / "pages");
        tests += result.isTest ? 1 : 0;
        if (result.isTest && !result.passed) {
            test::recordFailure(__FILE__, __LINE__, result.message);
        }
    }
    CHECK(tests > 0);
}
