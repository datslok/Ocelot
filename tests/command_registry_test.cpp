#include "test.h"

#include "core/command_registry.h"

#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Words = std::vector<std::string>;

bool splitThrows(const char* line) {
    try {
        core::splitCommandWords(line);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

bool addThrows(core::CommandRegistry& registry, const char* name) {
    try {
        registry.add(name, name, "Does nothing.", [](const core::CommandArguments&) { return core::commandOk(); });
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

// A registry with echo (its arguments joined by bars) and fail (throws).
void addExamples(core::CommandRegistry& registry) {
    registry.add("echo", "echo [words...]", "Says its words back.", [](const core::CommandArguments& arguments) {
        std::string text;
        for (const std::string& argument : arguments) {
            text += (text.empty() ? "" : "|") + argument;
        }
        return core::commandOk(text);
    });
    registry.add("fail", "fail", "Throws.", [](const core::CommandArguments&) -> core::CommandReply {
        throw std::invalid_argument("it went wrong");
    });
}

} // namespace

TEST(wordsSplitAtSpacesAndTabs) {
    CHECK(core::splitCommandWords("  set\tzoom   2 ") == (Words{"set", "zoom", "2"}));
    CHECK(core::splitCommandWords("").empty());
    CHECK(core::splitCommandWords(" \t ").empty());
}

TEST(quotesKeepSpacesAndJoinTheWordAroundThem) {
    CHECK(core::splitCommandWords("screenshot \"C:/my shots/a.png\"") == (Words{"screenshot", "C:/my shots/a.png"}));
    CHECK(core::splitCommandWords("set home=\"a b\"c") == (Words{"set", "home=a bc"}));
    CHECK(core::splitCommandWords("echo \"\" x") == (Words{"echo", "", "x"}));
}

// Inside quotes a backslash keeps a quote or a backslash; anywhere else it is an ordinary character.
TEST(backslashesEscapeOnlyInsideQuotes) {
    CHECK(core::splitCommandWords("echo \"say \\\"hi\\\" \\\\\"") == (Words{"echo", "say \"hi\" \\"}));
    CHECK(core::splitCommandWords("open C:\\Pages\\x\\a.html") == (Words{"open", "C:\\Pages\\x\\a.html"}));
    CHECK(core::splitCommandWords("echo \"a\\nb\"") == (Words{"echo", "a\\nb"}));
}

TEST(aQuoteLeftOpenThrows) {
    CHECK(splitThrows("echo \"open"));
    CHECK(splitThrows("\""));
    CHECK(!splitThrows("echo \"closed\""));
}

TEST(joinedWordsSplitBackToThemselves) {
    const std::vector<Words> examples = {
        {"set", "zoom", "2"}, {"echo", ""}, {"echo", "a b", "c\"d", "e\\f", "\"\\\""}, {"open", "C:\\x\\y.html"}};
    for (const Words& words : examples) {
        CHECK(core::splitCommandWords(core::joinCommandWords(words)) == words);
    }
    CHECK_EQUAL(core::joinCommandWords({"set", "zoom", "2"}), "set zoom 2");
    CHECK_EQUAL(core::joinCommandWords({"echo", "a b"}), "echo \"a b\"");
}

TEST(closestNamesPutThoseContainingTheNameFirst) {
    const Words candidates = {"window.zoom", "window.tabs", "zoom-in", "sound"};
    CHECK(core::closestNames("ZOOM", candidates) == (Words{"window.zoom", "zoom-in"}));
}

TEST(closestNamesFindTyposInTheWholeNameOrItsLastPart) {
    const Words candidates = {"window.zoom", "window.tabs", "sound"};
    CHECK(core::closestNames("sonud", candidates) == (Words{"sound"}));
    CHECK(core::closestNames("display.tbas", candidates) == (Words{"window.tabs"}));
    CHECK(core::closestNames("xyzzy", candidates).empty());
}

TEST(closestNamesGiveAtMostTheCountAsked) {
    const Words candidates = {"a1", "a2", "a3", "a4"};
    CHECK_EQUAL(core::closestNames("a", candidates).size(), std::size_t{3});
    CHECK_EQUAL(core::closestNames("a", candidates, 1).size(), std::size_t{1});
}

TEST(repliesTravelAsAStatusLineThenText) {
    CHECK_EQUAL(core::encodeReply(core::commandOk("zoom = 2")), "OK\nzoom = 2");
    CHECK_EQUAL(core::encodeReply(core::commandError("no")), "ERROR\nno");
    const core::CommandReply ok = core::decodeReply("OK\nline one\nline two");
    CHECK(ok.ok);
    CHECK_EQUAL(ok.text, "line one\nline two");
    const core::CommandReply error = core::decodeReply("ERROR\nbad");
    CHECK(!error.ok);
    CHECK_EQUAL(error.text, "bad");
}

TEST(anythingElseDecodesAsAnErrorHoldingWhatCame) {
    const core::CommandReply reply = core::decodeReply("HTTP/1.1 200 OK");
    CHECK(!reply.ok);
    CHECK_EQUAL(reply.text, "Not a reply from Ocelot: \"HTTP/1.1 200 OK\"");
}

TEST(commandNamesAreLowerCaseLettersDigitsAndDashes) {
    core::CommandRegistry registry;
    CHECK(!addThrows(registry, "save-settings2"));
    CHECK(addThrows(registry, "Save"));
    CHECK(addThrows(registry, "save settings"));
    CHECK(addThrows(registry, ""));
    CHECK(addThrows(registry, "save-settings2"));
    CHECK(addThrows(registry, "help"));
}

TEST(executeRunsTheNamedCommandOnTheRestOfTheLine) {
    core::CommandRegistry registry;
    addExamples(registry);
    const core::CommandReply reply = registry.execute("echo one \"two three\"");
    CHECK(reply.ok);
    CHECK_EQUAL(reply.text, "one|two three");
}

TEST(executeTurnsEveryProblemIntoAnErrorReply) {
    core::CommandRegistry registry;
    addExamples(registry);
    const core::CommandReply empty = registry.execute("   ");
    CHECK(!empty.ok);
    CHECK_EQUAL(empty.text, "No command given. \"help\" lists them all.");
    const core::CommandReply open = registry.execute("echo \"open");
    CHECK(!open.ok);
    const core::CommandReply thrown = registry.execute("fail");
    CHECK(!thrown.ok);
    CHECK_EQUAL(thrown.text, "it went wrong");
}

// An HTTP request's first line, as a web page's fetch would send it, is just an unknown command.
TEST(anUnknownCommandIsAnsweredWithTheNearestNames) {
    core::CommandRegistry registry;
    addExamples(registry);
    CHECK_EQUAL(registry.execute("ecoh hi").text,
                "No command called \"ecoh\". Did you mean echo? \"help\" lists them all.");
    CHECK_EQUAL(registry.execute("GET / HTTP/1.1").text, "No command called \"GET\". \"help\" lists them all.");
}

TEST(helpListsEveryCommandByNameWithItsDescription) {
    core::CommandRegistry registry;
    addExamples(registry);
    const core::CommandReply all = registry.execute("help");
    CHECK(all.ok);
    const std::string expected = std::string("echo [words...]\n    Says its words back.\n") + "fail\n    Throws.\n" +
                                 "help [command]\n    Lists every command, or shows one command's usage.";
    CHECK_EQUAL(all.text, expected);
    CHECK_EQUAL(registry.execute("help fail").text, "fail\n    Throws.");
    CHECK(!registry.execute("help nothing").ok);
    CHECK(!registry.execute("help echo fail").ok);
    CHECK_EQUAL(registry.commands().size(), std::size_t{3});
}
