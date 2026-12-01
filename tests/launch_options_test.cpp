#include "test.h"

#include "app/launch_options.h"

#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Words = std::vector<std::string>;

std::string refusal(const Words& arguments) {
    try {
        app::parseLaunchOptions(arguments);
    } catch (const std::invalid_argument& error) {
        return error.what();
    }
    return "(accepted)";
}

} // namespace

TEST(noOptionsIsARunningBrowserWithItsSettings) {
    const app::LaunchOptions options = app::parseLaunchOptions({});
    CHECK(!options.page.has_value());
    CHECK(!options.pipe.has_value());
    CHECK(options.settings.empty());
    CHECK(!options.send.has_value());
    CHECK(!options.fakeClock);
    CHECK(!options.hidden);
}

TEST(fakeClockIsAFlagGivenOnce) {
    CHECK(app::parseLaunchOptions({"--fake-clock", "--pipe", "claude"}).fakeClock);
    CHECK_EQUAL(refusal({"--fake-clock", "--fake-clock"}), "--fake-clock was given twice");
}

TEST(hiddenIsAFlagGivenOnce) {
    CHECK(app::parseLaunchOptions({"--pipe", "claude", "--hidden"}).hidden);
    CHECK_EQUAL(refusal({"--hidden", "--hidden"}), "--hidden was given twice");
}

TEST(pipeAndSetAreTakenInAnyOrder) {
    const app::LaunchOptions options =
        app::parseLaunchOptions({"--set", "window.zoom=2", "--pipe", "claude", "--set", "home=a b"});
    CHECK_EQUAL(options.pipe.value_or(""), "claude");
    REQUIRE_EQUAL(options.settings.size(), std::size_t{2});
    CHECK_EQUAL(options.settings[1].key, "home");
    CHECK_EQUAL(options.settings[1].value, "a b");
}

TEST(sendTakesEveryLaterWordAsTheCommand) {
    const app::LaunchOptions options = app::parseLaunchOptions({"--pipe", "claude", "--send", "set", "--pipe", "x y"});
    CHECK(options.send == (Words{"set", "--pipe", "x y"}));
    CHECK_EQUAL(options.pipe.value_or(""), "claude");
}

TEST(pipeWinsOverASetOfTheSameSetting) {
    const app::LaunchOptions options = app::parseLaunchOptions({"--pipe", "a", "--set", "commands.pipe=b"});
    const std::vector<core::SettingEntry> settings = app::launchSettings(options);
    REQUIRE_EQUAL(settings.size(), std::size_t{2});
    CHECK_EQUAL(settings[1].key, "commands.pipe");
    CHECK_EQUAL(settings[1].value, "a");
}

TEST(badOptionsAreRefusedWithWhatWasWrong) {
    CHECK_EQUAL(
        refusal({"--sned", "quit"}),
        std::string(
            "Unknown option \"--sned\". Options: <file>, --pipe <name>, --set <key=value>, --fake-clock, --hidden, ") +
            "--headless <file>, --dump dom|layout|png <out>, --send <command...>");
    CHECK_EQUAL(refusal({"--pipe"}), "--pipe needs a name");
    CHECK_EQUAL(refusal({"--pipe", "a b"}), "A pipe's name is 1 to 64 letters, digits and dashes, not \"a b\"");
    CHECK_EQUAL(refusal({"--pipe", "a", "--pipe", "b"}), "--pipe was given twice");
    CHECK_EQUAL(refusal({"--set"}), "--set needs key=value");
    CHECK_EQUAL(refusal({"--set", "zoom"}), "--set wants key=value, got \"zoom\"");
    CHECK_EQUAL(refusal({"--send"}), "--send needs a command");
}

// --headless and --dump come together, in either order (docs/research/HEADLESS_DOM.md); --set still applies.
TEST(headlessTakesAPageAndWhatToDump) {
    const app::LaunchOptions options = app::parseLaunchOptions(
        {"--dump", "dom", "out.txt", "--set", "html.fallbackEncoding=UTF-8", "--headless", "page.html"});
    REQUIRE(options.headless.has_value());
    CHECK_EQUAL(options.headless->page, "page.html");
    CHECK(options.headless->dump == app::DumpKind::dom);
    CHECK_EQUAL(options.headless->out, "out.txt");
    CHECK_EQUAL(options.settings.size(), std::size_t{1});
    CHECK(!app::parseLaunchOptions({}).headless.has_value());
    const app::LaunchOptions layout = app::parseLaunchOptions({"--headless", "page.html", "--dump", "layout", "o.txt"});
    REQUIRE(layout.headless.has_value());
    CHECK(layout.headless->dump == app::DumpKind::layout);
    const app::LaunchOptions png = app::parseLaunchOptions({"--headless", "page.html", "--dump", "png", "o.png"});
    REQUIRE(png.headless.has_value());
    CHECK(png.headless->dump == app::DumpKind::png);
}

TEST(headlessOptionsAreRefusedWithWhatWasWrong) {
    CHECK_EQUAL(refusal({"--headless"}), "--headless needs a file");
    CHECK_EQUAL(refusal({"--headless", "a.html"}), "--headless needs --dump dom|layout|png <out>");
    CHECK_EQUAL(refusal({"--dump", "dom", "out.txt"}), "--dump needs --headless <file>");
    CHECK_EQUAL(refusal({"--headless", "a.html", "--dump", "dom"}), "--dump needs what to dump and a file");
    CHECK_EQUAL(refusal({"--headless", "a.html", "--dump", "pdf", "out.pdf"}), "--dump takes dom, layout or png");
    CHECK_EQUAL(refusal({"--headless", "a.html", "--headless", "b.html", "--dump", "dom", "out.txt"}),
                "--headless was given twice");
    CHECK_EQUAL(refusal({"--headless", "a.html", "--dump", "dom", "a.txt", "--dump", "dom", "b.txt"}),
                "--dump was given twice");
}

// A headless run has no window and no pipe, so the options for them would be ignored: refused instead.
TEST(headlessRefusesTheWindowsOptions) {
    const std::string refused = "--headless runs without a window or pipe: not with --pipe, --hidden or --send";
    CHECK_EQUAL(refusal({"--headless", "a.html", "--dump", "dom", "out.txt", "--pipe", "claude"}), refused);
    CHECK_EQUAL(refusal({"--hidden", "--headless", "a.html", "--dump", "dom", "out.txt"}), refused);
    CHECK_EQUAL(refusal({"--headless", "a.html", "--dump", "dom", "out.txt", "--send", "quit"}), refused);
}

// A word not starting with -- is the page the window shows, in any place among the options; once, and not with a
// headless run, which names its own, nor --send, which shows nothing.
TEST(aPageIsAWordWithoutDashes) {
    const app::LaunchOptions options = app::parseLaunchOptions({"--hidden", "page.html", "--pipe", "a"});
    REQUIRE(options.page.has_value());
    CHECK_EQUAL(*options.page, "page.html");
    CHECK(options.hidden);
    CHECK(!options.headless.has_value());
    CHECK_EQUAL(refusal({"a.html", "b.html"}), "A page was given twice: \"a.html\" and \"b.html\"");
    const std::string refused = "A page is shown in the window: not with --headless, which names its own, or --send";
    CHECK_EQUAL(refusal({"a.html", "--headless", "b.html", "--dump", "dom", "out.txt"}), refused);
    CHECK_EQUAL(refusal({"a.html", "--send", "quit"}), refused);
    // After --send every word is the command's, a file name too.
    const app::LaunchOptions sending = app::parseLaunchOptions({"--send", "screenshot", "shot.png"});
    CHECK(!sending.page.has_value());
}
