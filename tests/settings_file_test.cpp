#include "test.h"

#include "core/settings_file.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// The first line of every settings file.
constexpr const char* fileHeader =
    "# Settings changed from their defaults. Delete a line to return that setting to its default.\n";

enum class Theme { Light, Dark, System };
constexpr std::array<const char*, 3> themeNames = {"Light", "Dark", "System"};

struct Example {
    double zoom = 1.0;
    double scale = 0.1;
    int tabs = 3;
    std::uint64_t cacheBytes = 1 << 20;
    bool sound = true;
    Theme theme = Theme::System;
    std::string home = "about:blank";
    std::string pipe = "ocelot";
};

void visit(Example& example, core::SettingsVisitor& visitor) {
    visitor.group("Window", [&] {
        visitor.field("Zoom", example.zoom, {.min = 0.25, .max = 5});
        visitor.field("Scale", example.scale, {.min = 0, .max = 1});
        visitor.field("Tabs", example.tabs, {.min = 1, .max = 100});
    });
    visitor.field("Cache bytes", example.cacheBytes, {.min = 0, .max = std::int64_t{1} << 40});
    visitor.field("Sound", example.sound);
    visitor.choice("Theme", example.theme, themeNames);
    visitor.field("Home", example.home, {.maxBytes = 16});
    visitor.field("Pipe", example.pipe, {.applies = core::FieldApplies::AtStartup});
}

core::SettingsWalk walkOf(Example& example) {
    return [&example](core::SettingsVisitor& visitor) { visit(example, visitor); };
}

std::vector<std::string> apply(Example& example, const std::vector<core::SettingEntry>& entries) {
    return core::applySettings(entries, walkOf(example), core::StartupFields::Apply);
}

bool sameEntries(const std::vector<core::SettingEntry>& actual, const std::vector<core::SettingEntry>& expected) {
    if (actual.size() != expected.size()) {
        return false;
    }
    for (std::size_t index = 0; index < actual.size(); ++index) {
        if (actual[index].key != expected[index].key || actual[index].value != expected[index].value) {
            return false;
        }
    }
    return true;
}

// A folder of its own under the system's temp folder, emptied first and removed at the end of the test.
class TempFolder {
public:
    explicit TempFolder(const char* name) : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }

    ~TempFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }

    const std::filesystem::path path;
};

void writeFile(const std::filesystem::path& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary);
    file << text;
}

} // namespace

TEST(captureWritesEachKindAsTheFileDoes) {
    Example example;
    const std::vector<core::SettingEntry> expected = {
        {"window.zoom", "1"}, {"window.scale", "0.1"}, {"window.tabs", "3"},        {"cacheBytes", "1048576"},
        {"sound", "true"},    {"theme", "System"},     {"home", "\"about:blank\""}, {"pipe", "\"ocelot\""}};
    CHECK(sameEntries(core::captureSettings(walkOf(example)), expected));
}

// The shortest text that reads back exactly: 1/3 needs 16 digits, 0.1 one.
TEST(numbersAreTheShortestTextThatReadsBackExactly) {
    Example example;
    example.zoom = 1.0 / 3.0;
    const std::vector<core::SettingEntry> captured = core::captureSettings(walkOf(example));
    REQUIRE_EQUAL(captured.size(), std::size_t{8});
    CHECK_EQUAL(captured[0].value, "0.3333333333333333");
    CHECK_EQUAL(captured[1].value, "0.1");
}

TEST(textIsQuotedWithItsSpecialCharactersEscaped) {
    CHECK_EQUAL(core::quotedText("plain"), "\"plain\"");
    CHECK_EQUAL(core::quotedText("say \"hi\"\\ now"), "\"say \\\"hi\\\"\\\\ now\"");
    CHECK_EQUAL(core::quotedText("two\nlines\r\tend"), "\"two\\nlines\\r\\tend\"");
}

TEST(applySetsEachKindFromItsText) {
    Example example;
    const std::vector<std::string> warnings = apply(example, {{"window.zoom", "2.5"},
                                                              {"window.tabs", "12"},
                                                              {"cacheBytes", "1099511627776"},
                                                              {"sound", "false"},
                                                              {"theme", "Dark"},
                                                              {"home", "\"a \\\"b\\\"\\n\""},
                                                              {"pipe", "\"claude\""}});
    CHECK(warnings.empty());
    CHECK_EQUAL(example.zoom, 2.5);
    CHECK_EQUAL(example.tabs, 12);
    CHECK_EQUAL(example.cacheBytes, std::uint64_t{1} << 40);
    CHECK_EQUAL(example.sound, false);
    CHECK(example.theme == Theme::Dark);
    CHECK_EQUAL(example.home, "a \"b\"\n");
    CHECK_EQUAL(example.pipe, "claude");
}

TEST(valuesPastTheLimitsAreClampedWithAWarning) {
    Example example;
    const std::vector<std::string> warnings = apply(example, {{"window.zoom", "9"}, {"window.tabs", "0"}});
    CHECK_EQUAL(example.zoom, 5.0);
    CHECK_EQUAL(example.tabs, 1);
    REQUIRE_EQUAL(warnings.size(), std::size_t{2});
    CHECK_EQUAL(warnings[0], "window.zoom: 9 is above its limit, 5 used");
    CHECK_EQUAL(warnings[1], "window.tabs: 0 is below its limit, 1 used");
}

// A value that does not read as its kind is skipped whole, the field keeping what it had.
TEST(valuesThatDoNotReadAsTheirKindAreSkipped) {
    Example example;
    const std::vector<std::string> warnings = apply(example, {{"window.zoom", "1.5x"},
                                                              {"window.scale", "nan"},
                                                              {"window.tabs", "inf"},
                                                              {"cacheBytes", "99999999999999999999999"},
                                                              {"sound", "yes"},
                                                              {"theme", "dark"},
                                                              {"home", "unquoted"},
                                                              {"pipe", "\"bad \\q escape\""}});
    REQUIRE_EQUAL(warnings.size(), std::size_t{8});
    Example defaults;
    CHECK(sameEntries(core::captureSettings(walkOf(example)), core::captureSettings(walkOf(defaults))));
    CHECK_EQUAL(warnings[0], "window.zoom: \"1.5x\" is not a number (kept 1)");
    CHECK_EQUAL(warnings[5], "theme: \"dark\" is not one of Light, Dark, System (kept System)");
}

// Text past its cap is skipped rather than cut, as a cut could split a character.
TEST(textPastItsCapIsSkipped) {
    Example example;
    const std::vector<std::string> warnings = apply(example, {{"home", "\"0123456789abcdefg\""}});
    CHECK_EQUAL(example.home, "about:blank");
    REQUIRE_EQUAL(warnings.size(), std::size_t{1});
    CHECK_EQUAL(warnings[0], "home: longer than its limit of 16 bytes (kept \"about:blank\")");
}

TEST(unknownKeysAreWarnedOfAndAreNotApplied) {
    Example example;
    const std::vector<std::string> warnings = apply(example, {{"window.colour", "red"}, {"sound", "false"}});
    REQUIRE_EQUAL(warnings.size(), std::size_t{1});
    CHECK_EQUAL(warnings[0], "window.colour: no such setting (kept in the file)");
    CHECK_EQUAL(example.sound, false);
}

TEST(aLaterEntryForTheSameKeyWins) {
    Example example;
    apply(example, {{"window.tabs", "5"}, {"window.tabs", "6"}});
    CHECK_EQUAL(example.tabs, 6);
}

TEST(keepingStartupFieldsLeavesThemAlone) {
    Example example;
    const std::vector<std::string> warnings =
        core::applySettings({{"pipe", "\"other\""}, {"sound", "false"}}, walkOf(example), core::StartupFields::Keep);
    CHECK(warnings.empty());
    CHECK_EQUAL(example.pipe, "ocelot");
    CHECK_EQUAL(example.sound, false);
}

TEST(unknownEntriesAreTheOnesNoFieldClaims) {
    Example example;
    const std::vector<core::SettingEntry> unknown =
        core::unknownEntries({{"future.thing", "1"}, {"sound", "false"}, {"window", "2"}}, walkOf(example));
    CHECK(sameEntries(unknown, {{"future.thing", "1"}, {"window", "2"}}));
}

TEST(theFileHoldsOnlyChangedValuesThenTheKeptOnes) {
    Example example;
    const std::vector<core::SettingEntry> defaults = core::captureSettings(walkOf(example));
    example.tabs = 7;
    example.home = "x y";
    const std::string text =
        core::formatSettingsText(core::captureSettings(walkOf(example)), defaults, {{"future.thing", "\"kept\""}});
    const std::string expected =
        std::string(fileHeader) + "window.tabs = 7\n" "home = \"x y\"\n" "future.thing = \"kept\"\n";
    CHECK_EQUAL(text, expected);
}

TEST(parsingReadsKeyValueLinesAndSkipsBlanksAndComments) {
    const core::ParsedSettings parsed =
        core::parseSettingsText("# comment\r\n\r\n  window.tabs =  7 \r\nhome = \"a = b\"\n   # indented comment\n");
    CHECK(parsed.warnings.empty());
    CHECK(sameEntries(parsed.entries, {{"window.tabs", "7"}, {"home", "\"a = b\""}}));
}

TEST(parsingWarnsOfMalformedLinesByNumber) {
    const core::ParsedSettings parsed = core::parseSettingsText("sound = true\nno equals here\n= 3\nkey =\n");
    CHECK(sameEntries(parsed.entries, {{"sound", "true"}}));
    REQUIRE_EQUAL(parsed.warnings.size(), std::size_t{3});
    CHECK_EQUAL(parsed.warnings[0], "line 2: expected \"key = value\", got \"no equals here\"");
    CHECK_EQUAL(parsed.warnings[1], "line 3: expected \"key = value\", got \"= 3\"");
    CHECK_EQUAL(parsed.warnings[2], "line 4: expected \"key = value\", got \"key =\"");
}

// Every field changed, saved and loaded into fresh defaults comes back the same.
TEST(changedSettingsSurviveFormatAndParse) {
    Example example;
    const std::vector<core::SettingEntry> defaults = core::captureSettings(walkOf(example));
    example = {.zoom = 1.0 / 3.0,
               .scale = 0.3,
               .tabs = 99,
               .cacheBytes = std::uint64_t{1} << 40,
               .sound = false,
               .theme = Theme::Light,
               .home = "q\"\\\n\r\t",
               .pipe = "p"};
    const std::vector<core::SettingEntry> changed = core::captureSettings(walkOf(example));
    Example loaded;
    const core::ParsedSettings parsed = core::parseSettingsText(core::formatSettingsText(changed, defaults, {}));
    CHECK(parsed.warnings.empty());
    CHECK(apply(loaded, parsed.entries).empty());
    CHECK(sameEntries(core::captureSettings(walkOf(loaded)), changed));
}

TEST(setOptionsSplitAtTheFirstEquals) {
    const core::SettingEntry entry = core::parseSetOption(" home = \"a=b\" ");
    CHECK_EQUAL(entry.key, "home");
    CHECK_EQUAL(entry.value, "\"a=b\"");
}

TEST(setOptionsNeedAKeyAndAValue) {
    for (const char* option : {"=3", "sound=", "sound", " = "}) {
        bool threw = false;
        try {
            core::parseSetOption(option);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK(threw);
    }
}

TEST(aMissingFileReadsAsNothing) {
    const TempFolder folder("ocelot_settings_missing");
    CHECK(!core::readTextFile(folder.path / "settings.cfg").has_value());
}

// The temp file is renamed over the old one, and none is left behind.
TEST(anAtomicWriteReplacesTheFileAndLeavesNoTempFile) {
    const TempFolder folder("ocelot_settings_atomic");
    const std::filesystem::path path = folder.path / "settings.cfg";
    core::writeTextFileAtomically(path, "first\n");
    core::writeTextFileAtomically(path, "second\n");
    CHECK_EQUAL(core::readTextFile(path).value_or(""), "second\n");
    int files = 0;
    for ([[maybe_unused]] const auto& entry : std::filesystem::directory_iterator(folder.path)) {
        ++files;
    }
    CHECK_EQUAL(files, 1);
}

TEST(anAtomicWriteIntoAMissingFolderThrows) {
    const TempFolder folder("ocelot_settings_no_folder");
    bool threw = false;
    try {
        core::writeTextFileAtomically(folder.path / "missing" / "settings.cfg", "x\n");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

// Defaults, then the file, then --set: the command line wins.
TEST(loadingLayersTheFileThenSetOptionsOverTheDefaults) {
    const TempFolder folder("ocelot_settings_load");
    const std::filesystem::path path = folder.path / "settings.cfg";
    writeFile(path, "window.tabs = 7\nsound = false\npipe = \"saved\"\nbroken line\n");
    Example example;
    core::SavedSettings saved(path, walkOf(example));
    const std::vector<std::string> warnings = saved.load({{"window.tabs", "9"}});
    CHECK_EQUAL(example.tabs, 9);
    CHECK_EQUAL(example.sound, false);
    CHECK_EQUAL(example.pipe, "saved");
    REQUIRE_EQUAL(warnings.size(), std::size_t{1});
    CHECK_EQUAL(warnings[0], "settings.cfg line 4: expected \"key = value\", got \"broken line\"");
    REQUIRE_EQUAL(saved.defaults().size(), std::size_t{8});
    CHECK_EQUAL(saved.defaults()[2].value, "3");
}

TEST(aSetOptionNotUsedExactlyAsGivenStopsTheLoad) {
    const TempFolder folder("ocelot_settings_bad_set");
    for (const core::SettingEntry& option :
         std::vector<core::SettingEntry>{{"window.tabs", "500"}, {"sound", "maybe"}, {"no.such", "1"}}) {
        Example example;
        core::SavedSettings saved(folder.path / "settings.cfg", walkOf(example));
        bool threw = false;
        try {
            saved.load({option});
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK(threw);
    }
}

// Saving writes the changes and whatever unknown lines the file holds at that moment, written by another copy too.
TEST(savingWritesTheChangesAndKeepsTheFilesUnknownLines) {
    const TempFolder folder("ocelot_settings_save");
    const std::filesystem::path path = folder.path / "settings.cfg";
    writeFile(path, "future.a = 1\n");
    Example example;
    core::SavedSettings saved(path, walkOf(example));
    saved.load({});
    writeFile(path, "future.a = 1\nfuture.b = \"two\"\nsound = false\n");
    example.tabs = 4;
    saved.save();
    const std::string expected = std::string(fileHeader) + "window.tabs = 4\n" "future.a = 1\n" "future.b = \"two\"\n";
    CHECK_EQUAL(core::readTextFile(path).value_or(""), expected);
}

// --set belongs to its launch, as Chromium's command line layer: saving keeps the file's value for it, unless the
// setting was changed again since.
TEST(savingLeavesOutWhatTheLaunchOptionsGave) {
    const TempFolder folder("ocelot_settings_launch_not_saved");
    const std::filesystem::path path = folder.path / "settings.cfg";
    writeFile(path, "window.tabs = 7\n");
    Example example;
    core::SavedSettings saved(path, walkOf(example));
    saved.load({{"pipe", "claude"}, {"window.tabs", "9"}, {"sound", "false"}});
    example.sound = true;
    saved.save();
    const std::string expected = std::string(fileHeader) + "window.tabs = 7\n";
    CHECK_EQUAL(core::readTextFile(path).value_or(""), expected);
    example.tabs = 12;
    saved.save();
    const std::string changed = std::string(fileHeader) + "window.tabs = 12\n";
    CHECK_EQUAL(core::readTextFile(path).value_or(""), changed);
}

// --set takes text as typed: --set pipe=claude, no quotes.
TEST(setOptionsTakeTextAsTyped) {
    const TempFolder folder("ocelot_settings_plain_set");
    Example example;
    core::SavedSettings saved(folder.path / "settings.cfg", walkOf(example));
    saved.load({core::parseSetOption("pipe=claude"), core::parseSetOption("home=a \"b\"")});
    CHECK_EQUAL(example.pipe, "claude");
    CHECK_EQUAL(example.home, "a \"b\"");
}

TEST(quotingTouchesOnlyTextFields) {
    Example example;
    const std::vector<core::SettingEntry> quoted =
        core::quoteTextValues({{"home", "a b"}, {"window.tabs", "4"}, {"nothing", "x"}}, walkOf(example));
    CHECK(sameEntries(quoted, {{"home", "\"a b\""}, {"window.tabs", "4"}, {"nothing", "x"}}));
}

TEST(describeGivesEachFieldsKindAndWhatItTakes) {
    Example example;
    const std::vector<core::SettingDescription> fields = core::describeSettings(walkOf(example));
    REQUIRE_EQUAL(fields.size(), std::size_t{8});
    CHECK_EQUAL(fields[0].key, "window.zoom");
    CHECK(fields[0].kind == core::SettingKind::Number);
    CHECK_EQUAL(fields[0].takes, "number 0.25 to 5");
    CHECK_EQUAL(fields[2].takes, "whole number 1 to 100");
    CHECK(fields[3].kind == core::SettingKind::Integer);
    CHECK_EQUAL(fields[3].takes, "whole number 0 to 1099511627776");
    CHECK_EQUAL(fields[4].takes, "true or false");
    CHECK(fields[5].kind == core::SettingKind::Choice);
    CHECK_EQUAL(fields[5].takes, "one of Light, Dark, System");
    CHECK(fields[6].kind == core::SettingKind::Text);
    CHECK_EQUAL(fields[6].takes, "text up to 16 bytes");
    CHECK(!fields[6].atStartup);
    CHECK(fields[7].atStartup);
}

TEST(setSettingSaysExactlyWhatHappened) {
    Example example;
    const core::SettingsWalk walk = walkOf(example);
    CHECK(core::setSetting(walk, "window.tabs", "5").outcome == core::SettingOutcome::Set);
    CHECK(core::setSetting(walk, "window.tabs", "500").outcome == core::SettingOutcome::Clamped);
    CHECK(core::setSetting(walk, "window.tabs", "five").outcome == core::SettingOutcome::Refused);
    CHECK(core::setSetting(walk, "window", "5").outcome == core::SettingOutcome::Unknown);
    CHECK(core::setSetting(walk, "pipe", "x").outcome == core::SettingOutcome::AtStartupOnly);
    const core::SettingChange text = core::setSetting(walk, "home", "a b");
    CHECK(text.outcome == core::SettingOutcome::Set);
    CHECK_EQUAL(text.value, "\"a b\"");
    CHECK_EQUAL(example.tabs, 100);
    CHECK_EQUAL(example.pipe, "ocelot");
}

TEST(theExampleDefaultsAreWithinTheirLimits) {
    Example example;
    const std::vector<std::string> problems = core::findLimitProblems(walkOf(example));
    CHECK(problems.empty());
}

TEST(limitProblemsNameEveryBadDefaultAndSlider) {
    struct Bad {
        double outside = 7;
        double noSlider = 1;
        std::int64_t backwards = 1;
        std::string tooLong = "12345";
    } bad;
    const core::SettingsWalk walk = [&bad](core::SettingsVisitor& visitor) {
        visitor.field("Outside", bad.outside, {.min = 0, .max = 5});
        visitor.field("No slider", bad.noSlider, {.min = 0});
        visitor.field("Backwards", bad.backwards, {.min = 0, .max = 9, .sliderMin = 5, .sliderMax = 2});
        visitor.field("Too long", bad.tooLong, {.maxBytes = 4});
    };
    const std::vector<std::string> problems = core::findLimitProblems(walk);
    REQUIRE_EQUAL(problems.size(), std::size_t{4});
    CHECK_EQUAL(problems[0], "outside: 7 is outside its limits");
    CHECK_EQUAL(problems[1], "noSlider: its slider range must be finite, ordered and within its limits");
    CHECK_EQUAL(problems[2], "backwards: its slider range must be finite, ordered and within its limits");
    CHECK_EQUAL(problems[3], "tooLong: \"12345\" is longer than its limit of 4 bytes");
}
