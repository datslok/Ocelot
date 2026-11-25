#include "test.h"

#include "core/settings_commands.h"

#include <array>
#include <filesystem>
#include <string>

namespace {

enum class Theme { Light, Dark };
constexpr std::array<const char*, 2> themeNames = {"Light", "Dark"};

struct Example {
    double zoom = 1.0;
    int tabs = 3;
    bool sound = true;
    Theme theme = Theme::Light;
    std::string home = "about:blank";
    std::string pipe = "ocelot";
};

void visit(Example& example, core::SettingsVisitor& visitor) {
    visitor.group("Window", [&] {
        visitor.field("Zoom", example.zoom, {.min = 0.25, .max = 5, .sliderMax = 3, .unit = "x"});
        visitor.field("Tabs", example.tabs, {.min = 1, .max = 100});
    });
    visitor.field("Sound", example.sound);
    visitor.choice("Theme", example.theme, themeNames);
    visitor.field("Home", example.home, {.maxBytes = 64});
    visitor.field("Pipe", example.pipe, {.applies = core::FieldApplies::AtStartup});
}

// A browser's settings and the registry its commands live in, saved to a temp folder of its own.
struct Fixture {
    explicit Fixture(const char* name)
        : folder(std::filesystem::temp_directory_path() / name),
          saved(folder / "settings.cfg", [this](core::SettingsVisitor& visitor) { visit(example, visitor); }) {
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        saved.load({});
        core::addSettingsCommands(registry, saved);
    }

    ~Fixture() {
        std::error_code ignored;
        std::filesystem::remove_all(folder, ignored);
    }

    core::CommandReply run(const char* line) {
        return registry.execute(line);
    }

    std::filesystem::path folder;
    Example example;
    core::SavedSettings saved;
    core::CommandRegistry registry;
};

} // namespace

TEST(setChangesASettingLiveAndSaysItsNewValue) {
    Fixture fixture("ocelot_commands_set");
    const core::CommandReply reply = fixture.run("set window.tabs 12");
    CHECK(reply.ok);
    CHECK_EQUAL(reply.text, "window.tabs = 12");
    CHECK_EQUAL(fixture.example.tabs, 12);
    CHECK(fixture.run("set window.zoom=2.5").ok);
    CHECK_EQUAL(fixture.example.zoom, 2.5);
}

TEST(setTakesTextAsTypedWithoutQuotes) {
    Fixture fixture("ocelot_commands_text");
    const core::CommandReply reply = fixture.run("set home \"https://example.com/a b\"");
    CHECK(reply.ok);
    CHECK_EQUAL(fixture.example.home, "https://example.com/a b");
    CHECK_EQUAL(reply.text, "home = \"https://example.com/a b\"");
}

TEST(setSaysWhenAValueWasClamped) {
    Fixture fixture("ocelot_commands_clamp");
    const core::CommandReply reply = fixture.run("set window.tabs 500");
    CHECK(reply.ok);
    CHECK_EQUAL(reply.text, "window.tabs = 100 (window.tabs: 500 is above its limit, 100 used)");
}

TEST(setRefusesAValueOfTheWrongKind) {
    Fixture fixture("ocelot_commands_refuse");
    const core::CommandReply reply = fixture.run("set sound maybe");
    CHECK(!reply.ok);
    CHECK_EQUAL(reply.text, "sound: \"maybe\" is not true or false (kept true)");
    CHECK_EQUAL(fixture.example.sound, true);
}

TEST(setRefusesAStartupSettingAndSaysHowToGiveIt) {
    Fixture fixture("ocelot_commands_startup");
    const core::CommandReply reply = fixture.run("set pipe other");
    CHECK(!reply.ok);
    const std::string expected = std::string("pipe is read only at start-up, so changing it now would do nothing. ") +
                                 "Give it at launch with --set pipe=other, or save it in settings.cfg.";
    CHECK_EQUAL(reply.text, expected);
    CHECK_EQUAL(fixture.example.pipe, "ocelot");
}

TEST(setNamesTheNearestKeysForAnUnknownOne) {
    Fixture fixture("ocelot_commands_unknown");
    const core::CommandReply reply = fixture.run("set window.tbas 4");
    CHECK(!reply.ok);
    CHECK_EQUAL(reply.text,
                "No setting or group called \"window.tbas\". Did you mean window.tabs? \"list\" shows every setting.");
    CHECK(!fixture.run("set window.tabs").ok);
}

TEST(getShowsOneSettingAGroupOrAll) {
    Fixture fixture("ocelot_commands_get");
    CHECK_EQUAL(fixture.run("get window.tabs").text, "window.tabs = 3");
    CHECK_EQUAL(fixture.run("get window").text, "window.zoom = 1\nwindow.tabs = 3");
    const std::string all = std::string("window.zoom = 1\nwindow.tabs = 3\nsound = true\ntheme = Light\n") +
                            "home = \"about:blank\"\npipe = \"ocelot\"";
    CHECK_EQUAL(fixture.run("get").text, all);
    CHECK_EQUAL(fixture.run("get all").text, fixture.run("get").text);
}

// "win" is the start of "window" but no group: a group's name ends at a dot.
TEST(aGroupNameMustEndAtADot) {
    Fixture fixture("ocelot_commands_group");
    const core::CommandReply reply = fixture.run("get win");
    CHECK(!reply.ok);
    CHECK(!fixture.run("get a b").ok);
}

TEST(listShowsWhatEachSettingTakes) {
    Fixture fixture("ocelot_commands_list");
    const std::string expected = std::string("window.zoom = 1    (number 0.25 to 5 (slider 0.25 to 3) x)\n") +
                                 "window.tabs = 3    (whole number 1 to 100)\n" + "sound = true    (true or false)\n" +
                                 "theme = Light    (one of Light, Dark)\n" +
                                 "home = \"about:blank\"    (text up to 64 bytes)\n" +
                                 "pipe = \"ocelot\"    (text up to 1024 bytes; read only at start-up)";
    CHECK_EQUAL(fixture.run("list").text, expected);
}

TEST(resetReturnsSettingsToTheirDefaultsButNotStartupOnes) {
    Fixture fixture("ocelot_commands_reset");
    fixture.example.tabs = 9;
    fixture.example.zoom = 2;
    fixture.example.sound = false;
    fixture.example.pipe = "changed";
    CHECK_EQUAL(fixture.run("reset window.tabs").text, "Reset 1 settings to their defaults");
    CHECK_EQUAL(fixture.example.tabs, 3);
    CHECK_EQUAL(fixture.example.zoom, 2.0);
    CHECK_EQUAL(fixture.run("reset all").text,
                "Reset 5 settings to their defaults (1 read only at start-up left as they are)");
    CHECK_EQUAL(fixture.example.zoom, 1.0);
    CHECK_EQUAL(fixture.example.sound, true);
    CHECK_EQUAL(fixture.example.pipe, "changed");
    CHECK(!fixture.run("reset").ok);
    CHECK(!fixture.run("reset nowhere").ok);
}

TEST(saveSettingsWritesTheChangedValues) {
    Fixture fixture("ocelot_commands_save");
    fixture.run("set window.tabs 8");
    const core::CommandReply reply = fixture.run("save-settings");
    CHECK(reply.ok);
    CHECK_EQUAL(reply.text, "Saved to settings.cfg");
    const std::string text = core::readTextFile(fixture.folder / "settings.cfg").value_or("");
    CHECK(text.find("window.tabs = 8\n") != std::string::npos);
    CHECK(text.find("sound") == std::string::npos);
    CHECK(!fixture.run("save-settings now").ok);
}

TEST(theCommandsAreListedByHelp) {
    Fixture fixture("ocelot_commands_help");
    std::string names;
    for (const core::CommandInfo& command : fixture.registry.commands()) {
        names += command.name + " ";
    }
    CHECK_EQUAL(names, "get help list reset save-settings set ");
}
