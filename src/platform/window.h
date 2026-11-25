#pragma once

#include "core/settings_visitor.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct SDL_Window;

namespace platform {

/*
 * The browser's window, through SDL3 (docs/research/WINDOW.md). The rest of the engine never sees SDL: it gets our
 * own events, and the window waits for them asleep, with no CPU used and no wake-ups while nothing happens.
 *
 * - SDL starts with video alone, and without raising Windows' timer resolution to 1 ms, which it does by default
 *   and which keeps the CPU from its power-saving states.
 * - The window exists before the first wait: without one SDL's wait polls every millisecond.
 * - One window at a time, made and used on the main thread; wake() alone may be called from any thread.
 */

// The window's size when it opens, in pixels.
struct WindowSettings {
    int width = 1024;
    int height = 768;
};

void visit(WindowSettings& settings, core::SettingsVisitor& visitor);

struct WindowOptions {
    std::string title;
    int width = 1024;
    int height = 768;
    // Never shown: Claude's copies and the tests, so nothing appears on the user's screen.
    bool hidden = false;
};

enum class WindowEvent {
    // The close button, Alt+F4, or the system asking the program to end.
    closeRequested,
    // wake() was called: something on another thread has work for the main thread.
    woken,
};

class Window {
public:
    // Throws std::runtime_error when SDL or the window cannot start.
    explicit Window(const WindowOptions& options);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    int width() const;
    int height() const;
    bool isShown() const;

    // Sleeps until at least one event, or until the timeout passes (then returns none). Without a timeout it waits
    // as long as it takes, which is what the main loop does.
    std::vector<WindowEvent> waitForEvents(std::optional<std::chrono::milliseconds> timeout = std::nullopt);

    // Ends a wait from any thread. Wakes before the next wait returns are one woken event.
    void wake();

    // Asks the window to close as its close button does, through the same event.
    void requestClose();

private:
    SDL_Window* window = nullptr;
    std::uint32_t wakeEventType = 0;
    std::atomic<bool> wakePending = false;
};

} // namespace platform
