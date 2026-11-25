#include "platform/command_pipe.h"

#include "core/command_registry.h"

#include <windows.h>

#include <sddl.h>

#include <condition_variable>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>

namespace platform {

namespace {

constexpr std::size_t longestPipeName = 64;

// A client that connected sends its line, and closes after the reply, within this; a stuck one is let go.
constexpr DWORD clientMilliseconds = 10'000;

// What the pipe reads at a time; a longer message comes in several reads (ERROR_MORE_DATA).
constexpr DWORD chunkBytes = 4096;

// The pipe's own buffers in each direction; messages longer than them still pass, in pieces.
constexpr DWORD bufferBytes = 64 * 1024;

std::wstring pipePath(std::string_view name) {
    std::wstring path = L"\\\\.\\pipe\\ocelot-";
    for (const char character : name) {
        path += static_cast<wchar_t>(character);
    }
    return path;
}

// Closes a Windows handle when it goes out of scope.
class Handle {
public:
    explicit Handle(HANDLE handle = nullptr) : handle(handle) {}

    ~Handle() {
        if (valid()) {
            CloseHandle(handle);
        }
    }

    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;

    bool valid() const {
        return handle != nullptr && handle != INVALID_HANDLE_VALUE;
    }

    HANDLE get() const {
        return handle;
    }

private:
    HANDLE handle;
};

enum class Io { Done, MoreData, Failed, Stopped, TimedOut };

/*
 * Finishes an overlapped read, write or connect that the call returned started for: waits for it, for the stop event
 * (null for none) or for the timeout, whichever comes first, and cancels it on the last two so its buffer is free.
 * bytes is what moved. A message longer than the read is MoreData, its next part waiting.
 */
Io finish(HANDLE file, OVERLAPPED& overlapped, BOOL started, DWORD& bytes, HANDLE stop, DWORD milliseconds) {
    bytes = 0;
    if (!started) {
        const DWORD error = GetLastError();
        if (error == ERROR_MORE_DATA) {
            GetOverlappedResult(file, &overlapped, &bytes, FALSE);
            return Io::MoreData;
        }
        if (error != ERROR_IO_PENDING) {
            return Io::Failed;
        }
        const HANDLE events[2] = {overlapped.hEvent, stop};
        const DWORD woken = WaitForMultipleObjects(stop == nullptr ? 1 : 2, events, FALSE, milliseconds);
        if (woken != WAIT_OBJECT_0) {
            CancelIoEx(file, &overlapped);
            GetOverlappedResult(file, &overlapped, &bytes, TRUE);
            return woken == WAIT_TIMEOUT ? Io::TimedOut : Io::Stopped;
        }
    }
    if (!GetOverlappedResult(file, &overlapped, &bytes, FALSE)) {
        return GetLastError() == ERROR_MORE_DATA ? Io::MoreData : Io::Failed;
    }
    return Io::Done;
}

OVERLAPPED overlappedWith(HANDLE event) {
    OVERLAPPED overlapped{};
    overlapped.hEvent = event;
    ResetEvent(event);
    return overlapped;
}

// One whole message. Done with the message; TooLong once it passes the limit (the rest is left unread); or why not.
enum class Read { Done, TooLong, Failed };

Read readMessage(HANDLE file, HANDLE event, HANDLE stop, DWORD milliseconds, std::size_t limit, std::string& message) {
    message.clear();
    char chunk[chunkBytes];
    while (true) {
        OVERLAPPED overlapped = overlappedWith(event);
        DWORD bytes = 0;
        const BOOL started = ReadFile(file, chunk, chunkBytes, nullptr, &overlapped);
        const Io io = finish(file, overlapped, started, bytes, stop, milliseconds);
        if (io != Io::Done && io != Io::MoreData) {
            return Read::Failed;
        }
        message.append(chunk, bytes);
        if (message.size() > limit) {
            return Read::TooLong;
        }
        if (io == Io::Done) {
            return Read::Done;
        }
    }
}

bool writeMessage(HANDLE file, HANDLE event, HANDLE stop, DWORD milliseconds, std::string_view bytes) {
    if (bytes.size() > MAXDWORD) {
        return false;
    }
    OVERLAPPED overlapped = overlappedWith(event);
    DWORD written = 0;
    const BOOL started = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), nullptr, &overlapped);
    return finish(file, overlapped, started, written, stop, milliseconds) == Io::Done && written == bytes.size();
}

// Only this user, in full: "D:P" a protected DACL (nothing inherited), one entry allowing GA (all) to the user's SID.
// Without it a pipe lets Everyone read (Microsoft's named pipe security docs).
std::wstring currentUserOnly() {
    HANDLE rawToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &rawToken)) {
        throw std::runtime_error("Could not read this process's user (OpenProcessToken)");
    }
    const Handle token(rawToken);
    DWORD size = 0;
    GetTokenInformation(token.get(), TokenUser, nullptr, 0, &size);
    if (size < sizeof(TOKEN_USER)) {
        throw std::runtime_error("Could not read this process's user (GetTokenInformation)");
    }
    std::vector<unsigned char> buffer(size);
    if (!GetTokenInformation(token.get(), TokenUser, buffer.data(), size, &size)) {
        throw std::runtime_error("Could not read this process's user (GetTokenInformation)");
    }
    // The OS wrote a TOKEN_USER at the buffer's start, of the size it asked for (checked above).
    const TOKEN_USER* user = reinterpret_cast<const TOKEN_USER*>(buffer.data());
    LPWSTR sidText = nullptr;
    if (!ConvertSidToStringSidW(user->User.Sid, &sidText)) {
        throw std::runtime_error("Could not read this process's user (ConvertSidToStringSid)");
    }
    std::wstring descriptor = L"D:P(A;;GA;;;" + std::wstring(sidText) + L")";
    LocalFree(sidText);
    return descriptor;
}

HANDLE createPipe(const std::wstring& path) {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(currentUserOnly().c_str(), SDDL_REVISION_1, &descriptor,
                                                              nullptr)) {
        throw std::runtime_error("Could not make the command pipe's security descriptor");
    }
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;
    // One instance, made first: FILE_FLAG_FIRST_PIPE_INSTANCE fails if the name exists, so nothing squats it.
    const HANDLE pipe =
        CreateNamedPipeW(path.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                         PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                         bufferBytes, bufferBytes, 0, &attributes);
    const DWORD error = GetLastError();
    LocalFree(descriptor);
    if (pipe == INVALID_HANDLE_VALUE) {
        if (error == ERROR_ACCESS_DENIED || error == ERROR_PIPE_BUSY) {
            throw std::runtime_error("The command pipe is in use by another program or another Ocelot");
        }
        throw std::runtime_error("Could not make the command pipe (error " + std::to_string(error) + ")");
    }
    return pipe;
}

} // namespace

bool isPipeName(std::string_view name) {
    if (name.empty() || name.size() > longestPipeName) {
        return false;
    }
    for (const char character : name) {
        const bool letterOrDigit = (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
                                   (character >= '0' && character <= '9');
        if (!letterOrDigit && character != '-') {
            return false;
        }
    }
    return true;
}

void visit(CommandPipeSettings& settings, core::SettingsVisitor& visitor) {
    visitor.field("Enabled", settings.enabled, core::FieldApplies::AtStartup);
    visitor.field("Pipe", settings.name, {.maxBytes = longestPipeName, .applies = core::FieldApplies::AtStartup});
}

struct CommandPipeServer::State {
    Handle pipe;
    Handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    Handle io{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    std::function<void()> wake;

    std::mutex mutex;
    std::condition_variable replied;
    std::vector<CommandRequest> arrived;
    std::map<std::uint64_t, std::string> replies;
    bool stopping = false;
    std::uint64_t nextId = 1;

    std::thread thread;

    explicit State(HANDLE pipe, std::function<void()> wake) : pipe(pipe), wake(std::move(wake)) {}

    // Waits for a client; false once stopping.
    bool connect() {
        OVERLAPPED overlapped = overlappedWith(io.get());
        if (ConnectNamedPipe(pipe.get(), &overlapped)) {
            return true;
        }
        if (GetLastError() == ERROR_PIPE_CONNECTED) {
            return true;
        }
        DWORD bytes = 0;
        const Io result = finish(pipe.get(), overlapped, FALSE, bytes, stop.get(), INFINITE);
        return result == Io::Done;
    }

    // Hands the line to the main loop and waits for its reply; nothing when stopping before it came. A reply given
    // just before stopping (quit's) is still taken.
    std::optional<std::string> handOver(std::string line) {
        std::uint64_t id = 0;
        {
            std::lock_guard lock(mutex);
            id = nextId++;
            arrived.push_back({.id = id, .line = std::move(line)});
        }
        wake();
        std::unique_lock lock(mutex);
        replied.wait(lock, [&] { return stopping || replies.contains(id); });
        if (!replies.contains(id)) {
            return std::nullopt;
        }
        std::string reply = std::move(replies[id]);
        replies.erase(id);
        return reply;
    }

    // One client: its line, the reply, then waiting for it to close (reading until the pipe breaks), so the reply is
    // read before the pipe is disconnected, which would drop it. A reply once given is sent even while stopping (no
    // stop event), within the client's time, so quit's reply arrives.
    void serveOne() {
        std::string line;
        const Read read = readMessage(pipe.get(), io.get(), stop.get(), clientMilliseconds, maxCommandLineBytes, line);
        if (read == Read::Failed) {
            return;
        }
        std::optional<std::string> reply;
        if (read == Read::TooLong) {
            reply = core::encodeReply(core::commandError("The command line is longer than " +
                                                         std::to_string(maxCommandLineBytes) + " bytes"));
        } else {
            reply = handOver(std::move(line));
        }
        if (!reply || !writeMessage(pipe.get(), io.get(), nullptr, clientMilliseconds, *reply)) {
            return;
        }
        std::string ignored;
        readMessage(pipe.get(), io.get(), nullptr, clientMilliseconds, 0, ignored);
    }

    void run() {
        while (connect()) {
            serveOne();
            DisconnectNamedPipe(pipe.get());
        }
    }
};

CommandPipeServer::CommandPipeServer(const std::string& name, std::function<void()> wake) {
    if (!isPipeName(name)) {
        throw std::invalid_argument("A pipe's name is 1 to 64 letters, digits and dashes, not \"" + name + "\"");
    }
    state = std::make_unique<State>(createPipe(pipePath(name)), std::move(wake));
    if (!state->stop.valid() || !state->io.valid()) {
        throw std::runtime_error("Could not make the command pipe's events");
    }
    state->thread = std::thread([this] { state->run(); });
}

CommandPipeServer::~CommandPipeServer() {
    {
        std::lock_guard lock(state->mutex);
        state->stopping = true;
    }
    SetEvent(state->stop.get());
    state->replied.notify_all();
    state->thread.join();
}

std::vector<CommandRequest> CommandPipeServer::take() {
    std::lock_guard lock(state->mutex);
    std::vector<CommandRequest> taken;
    taken.swap(state->arrived);
    return taken;
}

void CommandPipeServer::reply(std::uint64_t id, std::string_view bytes) {
    {
        std::lock_guard lock(state->mutex);
        state->replies[id] = std::string(bytes);
    }
    state->replied.notify_all();
}

/*
 * SECURITY_IDENTIFICATION: the browser may learn who the client is but never act as it, should another program have
 * taken the name first. A busy pipe (another client being served) is waited for, up to the reply time.
 */
std::string sendCommand(std::string_view name, std::string_view line) {
    if (!isPipeName(name)) {
        throw std::runtime_error("A pipe's name is 1 to 64 letters, digits and dashes, not \"" + std::string(name) +
                                 "\"");
    }
    const std::wstring path = pipePath(name);
    const ULONGLONG deadline = GetTickCount64() + commandReplySeconds * 1000ULL;
    HANDLE opened = INVALID_HANDLE_VALUE;
    while (true) {
        opened = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                             FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (opened != INVALID_HANDLE_VALUE) {
            break;
        }
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND) {
            throw std::runtime_error("No Ocelot is listening on the pipe \"" + std::string(name) + "\"");
        }
        if (error != ERROR_PIPE_BUSY || GetTickCount64() > deadline) {
            throw std::runtime_error("Could not open the pipe \"" + std::string(name) + "\" (error " +
                                     std::to_string(error) + ")");
        }
        WaitNamedPipeW(path.c_str(), 1000);
    }
    const Handle pipe(opened);
    DWORD mode = PIPE_READMODE_MESSAGE;
    const Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!SetNamedPipeHandleState(pipe.get(), &mode, nullptr, nullptr) || !event.valid()) {
        throw std::runtime_error("Could not set up the pipe \"" + std::string(name) + "\"");
    }
    if (!writeMessage(pipe.get(), event.get(), nullptr, clientMilliseconds, line)) {
        throw std::runtime_error("Could not send the command to the pipe \"" + std::string(name) + "\"");
    }
    std::string reply;
    if (readMessage(pipe.get(), event.get(), nullptr, commandReplySeconds * 1000, SIZE_MAX, reply) != Read::Done) {
        throw std::runtime_error("Ocelot closed the pipe \"" + std::string(name) + "\" without replying");
    }
    return reply;
}

} // namespace platform
