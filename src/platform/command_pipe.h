#pragma once

#include "core/settings_visitor.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace platform {

/*
 * Commands to a running browser over a named pipe (core/command_registry.h holds the commands themselves): \\.\pipe\
 * ocelot-<name>, open to the current user only, refusing other machines, and refusing to start when another program
 * holds the name. A pipe, not a TCP port, because any web page can send requests to a port on 127.0.0.1 and none can
 * open a pipe (docs/research/SETTINGS_COMMANDS.md).
 *
 * One command per connection, as whole messages: the client sends the line, the browser replies with one message, the
 * client closes. A thread waits on the pipe asleep and wakes the main loop when a line arrives; the commands run on
 * the main thread, so they land between events like a key press.
 */

// The longest command line taken; past it the client is answered with an error.
inline constexpr std::size_t maxCommandLineBytes = 64 * 1024;

// How long a client waits for its reply: a command may take a while (a screenshot of a long page).
inline constexpr int commandReplySeconds = 300;

// Pipe names are 1 to 64 ASCII letters, digits and dashes, so a name never reaches outside \\.\pipe\.
bool isPipeName(std::string_view name);

// The start-up settings of the command pipe: whether a running browser listens, and on which name.
struct CommandPipeSettings {
    bool enabled = true;
    std::string name = "main";
};

void visit(CommandPipeSettings& settings, core::SettingsVisitor& visitor);

struct CommandRequest {
    std::uint64_t id; // for reply
    std::string line;
};

class CommandPipeServer {
public:
    // Opens the pipe and starts its thread. wake is called on that thread each time a line arrives, so the main loop
    // can take it. Throws std::invalid_argument for a bad name and std::runtime_error when the name is in use (another
    // browser listening, or another program squatting it) or the pipe cannot be made.
    CommandPipeServer(const std::string& name, std::function<void()> wake);

    // Stops the thread; a client still waiting for its reply gets none and sees the pipe close.
    ~CommandPipeServer();

    CommandPipeServer(const CommandPipeServer&) = delete;
    CommandPipeServer& operator=(const CommandPipeServer&) = delete;

    // The lines that arrived since the last call, in order, without waiting.
    std::vector<CommandRequest> take();

    // A request's reply; the pipe's thread sends it and serves the next client.
    void reply(std::uint64_t id, std::string_view bytes);

private:
    struct State;
    std::unique_ptr<State> state;
};

// Sends one command line to the browser listening on the pipe and waits for its whole reply. Throws std::runtime_error
// when no browser listens there or no reply comes within commandReplySeconds.
std::string sendCommand(std::string_view name, std::string_view line);

} // namespace platform
