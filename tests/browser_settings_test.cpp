#include "test.h"

#include "app/browser_settings.h"
#include "core/settings_file.h"

#include <string>
#include <vector>

TEST(everyBrowserSettingsDefaultIsWithinItsLimits) {
    app::BrowserSettings settings;
    const std::vector<std::string> problems = core::findLimitProblems(app::walkOf(settings));
    for (const std::string& problem : problems) {
        CHECK_EQUAL(problem, "");
    }
}

// The keys settings.cfg, --set and the drive-browser skill use; renaming one loses what people saved.
TEST(theBrowserSettingsKeysAreKept) {
    app::BrowserSettings settings;
    std::string keys;
    for (const core::SettingEntry& entry : core::captureSettings(app::walkOf(settings))) {
        keys += entry.key + "=" + entry.value + " ";
    }
    const std::string expected = std::string("commands.enabled=true commands.pipe=\"main\" ") +
                                 "window.width=1024 window.height=768 window.printInput=false " +
                                 "window.background.red=255 window.background.green=255 window.background.blue=255 ";
    CHECK_EQUAL(keys, expected);
}
