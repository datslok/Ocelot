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
    const std::string expected =
        std::string("commands.enabled=true commands.pipe=\"main\" ") +
        "window.width=1024 window.height=768 window.printInput=false " + "appearance.colorScheme=dark " +
        "scroll.lineStep=40 scroll.pageShare=0.875 scroll.wheelNotch=100 " +
        "text.glyphCacheKilobytes=2048 text.gamma=0 text.contrast=1 " + "html.fallbackEncoding=windows-1252 " +
        "style.defaultFontSize=16 style.monospaceFontSize=13 " + "headless.width=800 headless.height=600 ";
    CHECK_EQUAL(keys, expected);
}
