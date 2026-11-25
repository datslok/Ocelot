#include "test.h"

#include "platform/command_pipe.h"

#include <chrono>
#include <condition_variable>
#include <future>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace std::chrono_literals;

// A server whose wake call is counted, so a test can wait for a line the way the main loop does.
class Served {
public:
    explicit Served(const std::string& name) : server(name, [this] { wake(); }) {}

    // The next line, or nothing when none arrives within the wait.
    std::optional<platform::CommandRequest> next(std::chrono::milliseconds wait = 10s) {
        std::unique_lock lock(mutex);
        woken.wait_for(lock, wait, [this] {
            for (const platform::CommandRequest& request : server.take()) {
                waiting.push_back(request);
            }
            return !waiting.empty();
        });
        if (waiting.empty()) {
            return std::nullopt;
        }
        const platform::CommandRequest request = waiting.front();
        waiting.erase(waiting.begin());
        return request;
    }

    // Answers the next line with the reply, and gives back the line.
    std::string answer(const std::string& reply) {
        const std::optional<platform::CommandRequest> request = next();
        if (!request) {
            return "(no line came)";
        }
        server.reply(request->id, reply);
        return request->line;
    }

    platform::CommandPipeServer server;

private:
    void wake() {
        std::lock_guard lock(mutex);
        woken.notify_all();
    }

    std::mutex mutex;
    std::condition_variable woken;
    std::vector<platform::CommandRequest> waiting;
};

std::future<std::string> sendLater(const std::string& name, const std::string& line) {
    return std::async(std::launch::async, [name, line] { return platform::sendCommand(name, line); });
}

// The reply, or why none came within a while, so a broken pipe fails a test instead of hanging it.
std::string replyOf(std::future<std::string>& reply) {
    if (reply.wait_for(10s) != std::future_status::ready) {
        return "(no reply within 10 s)";
    }
    try {
        return reply.get();
    } catch (const std::exception& error) {
        return std::string("(failed: ") + error.what() + ")";
    }
}

bool sendThrows(const std::string& name, const std::string& line) {
    try {
        platform::sendCommand(name, line);
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

} // namespace

TEST(pipeNamesAreShortRunsOfLettersDigitsAndDashes) {
    CHECK(platform::isPipeName("main"));
    CHECK(platform::isPipeName("claude-2"));
    CHECK(!platform::isPipeName(""));
    CHECK(!platform::isPipeName("a b"));
    CHECK(!platform::isPipeName("..\\other"));
    CHECK(!platform::isPipeName("a\\b"));
    CHECK(!platform::isPipeName("a/b"));
    CHECK(platform::isPipeName(std::string(64, 'x')));
    CHECK(!platform::isPipeName(std::string(65, 'x')));
}

// Each test declares its replies before its server, so a test that ends early stops the server first and the waiting
// client gives up, rather than the test waiting the client's full reply time.
TEST(aLineSentArrivesAndItsReplyComesBack) {
    std::future<std::string> reply;
    Served served("test-round-trip");
    reply = sendLater("test-round-trip", "get window.zoom");
    CHECK_EQUAL(served.answer("OK\nwindow.zoom = 1"), "get window.zoom");
    CHECK_EQUAL(replyOf(reply), "OK\nwindow.zoom = 1");
}

TEST(aLongReplyComesBackWhole) {
    std::future<std::string> reply;
    Served served("test-long-reply");
    const std::string longReply(1024 * 1024, 'r');
    reply = sendLater("test-long-reply", "stats");
    served.answer(longReply);
    CHECK(replyOf(reply) == longReply);
}

TEST(clientsAreServedOneAfterAnother) {
    std::future<std::string> first;
    std::future<std::string> second;
    Served served("test-two-clients");
    first = sendLater("test-two-clients", "one");
    CHECK_EQUAL(served.answer("first"), "one");
    CHECK_EQUAL(replyOf(first), "first");
    second = sendLater("test-two-clients", "two");
    CHECK_EQUAL(served.answer("second"), "two");
    CHECK_EQUAL(replyOf(second), "second");
}

// Past the limit the pipe answers by itself and never hands the line over.
TEST(aLineTooLongIsAnsweredWithAnErrorAndNotHandedOver) {
    std::future<std::string> reply;
    std::future<std::string> after;
    Served served("test-too-long");
    reply = sendLater("test-too-long", std::string(platform::maxCommandLineBytes + 1, 'x'));
    CHECK(!served.next(200ms).has_value());
    CHECK(replyOf(reply).starts_with("ERROR\n"));
    after = sendLater("test-too-long", "next");
    CHECK_EQUAL(served.answer("fine"), "next");
    CHECK_EQUAL(replyOf(after), "fine");
}

TEST(aLineAtTheLimitIsTaken) {
    std::future<std::string> reply;
    Served served("test-at-limit");
    const std::string line(platform::maxCommandLineBytes, 'x');
    reply = sendLater("test-at-limit", line);
    CHECK(served.answer("OK\n") == line);
    CHECK_EQUAL(replyOf(reply), "OK\n");
}

// FILE_FLAG_FIRST_PIPE_INSTANCE: a second server, or a program squatting the name, cannot open it.
TEST(aNameInUseCannotBeOpenedAgain) {
    Served served("test-taken");
    bool threw = false;
    try {
        platform::CommandPipeServer second("test-taken", [] {});
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

TEST(sendingWithNoBrowserListeningThrows) {
    CHECK(sendThrows("test-nobody-here", "get"));
}

TEST(aBadNameIsRefused) {
    bool threw = false;
    try {
        platform::CommandPipeServer server("a b", [] {});
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(sendThrows("a\\b", "get"));
}

TEST(stoppingWhileIdleIsQuick) {
    const auto start = std::chrono::steady_clock::now();
    {
        Served served("test-stop-idle");
    }
    CHECK(std::chrono::steady_clock::now() - start < 2s);
}

// The browser quitting with a line unanswered: the client sees an error, not a hang.
TEST(stoppingWithALineUnansweredFailsTheClient) {
    std::future<std::string> reply;
    {
        Served served("test-stop-waiting");
        reply = std::async(std::launch::async, [] {
            try {
                return platform::sendCommand("test-stop-waiting", "wait");
            } catch (const std::runtime_error&) {
                return std::string("(failed)");
            }
        });
        CHECK(served.next().has_value());
    }
    REQUIRE(reply.wait_for(10s) == std::future_status::ready);
    CHECK_EQUAL(reply.get(), "(failed)");
}

// quit replies and the browser ends at once: the reply given before stopping still reaches the client.
TEST(aReplyGivenJustBeforeStoppingIsStillSent) {
    std::future<std::string> reply;
    {
        Served served("test-reply-then-stop");
        reply = sendLater("test-reply-then-stop", "quit");
        served.answer("OK\nQuitting");
    }
    CHECK_EQUAL(replyOf(reply), "OK\nQuitting");
}

TEST(thePipeSettingsAreItsNameAndWhetherItListens) {
    platform::CommandPipeSettings settings;
    std::vector<std::string> labels;
    struct Recorder : core::SettingsVisitor {
        std::vector<std::string>* labels;
        void visitNumber(const char*, double&, const core::NumberLimits&) override {}
        void visitInteger(const char*, std::int64_t&, const core::IntegerLimits&) override {}
        void visitBool(const char* label, bool&, core::FieldApplies applies) override {
            labels->push_back(std::string(label) + (applies == core::FieldApplies::AtStartup ? " at start-up" : ""));
        }
        void visitText(const char* label, std::string&, const core::TextLimits& limits) override {
            labels->push_back(std::string(label) +
                              (limits.applies == core::FieldApplies::AtStartup ? " at start-up" : ""));
        }
        void visitChoice(const char*, int&, const char* const*, int, core::FieldApplies) override {}
        void visitGroup(const char*, const std::function<void()>& contents) override {
            contents();
        }
    } recorder;
    recorder.labels = &labels;
    platform::visit(settings, recorder);
    CHECK(labels == (std::vector<std::string>{"Enabled at start-up", "Pipe at start-up"}));
    CHECK_EQUAL(settings.name, "main");
}
