#pragma once

#include "base/pixel_buffer.h"
#include "base/rect.h"
#include "core/settings_visitor.h"
#include "platform/input.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

struct SDL_Window;
union SDL_Event;

namespace platform {

/*
 * The browser's window, through SDL3 (docs/research/WINDOW.md). The rest of the engine never sees SDL: it gets our
 * own events, and the window waits for them asleep, with no CPU used and no wake-ups while nothing happens.
 *
 * - SDL starts with video alone, and without raising Windows' timer resolution to 1 ms, which it does by default
 *   and which keeps the CPU from its power-saving states.
 * - The window exists before the first wait: without one SDL's wait polls every millisecond.
 * - One window at a time, made and used on the main thread; wake() alone may be called from any thread.
 * - Pixels reach the screen through SDL's window surface: a GDI bitmap on Windows, copied to the screen only where
 *   present() is told something changed.
 */

// The window's size when it opens, in pixels, and whether its input is printed.
struct WindowSettings {
    int width = 1024;
    int height = 768;
    // Each key, text, pointer and wheel event printed as it arrives, to see what input the browser gets.
    bool printInput = false;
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
    // The window's pixels need showing again whole: its size or display scale changed. Windows asking for them
    // (uncovered, grown) is answered at once by the repaint function instead (setRepaint).
    repaintNeeded,
    // Keys, text, the pointer or the wheel: takeInput() has them.
    input,
};

class Window {
public:
    // Throws std::runtime_error when SDL or the window cannot start.
    explicit Window(const WindowOptions& options);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // The size in pixels, which on Windows are the screen's own (docs/research/WINDOW.md, "High DPI").
    int width() const;
    int height() const;
    bool isShown() const;

    // The monitor's scale: 1.0 at 100%, 1.5 at 150%. Kept for devicePixelRatio, which layout will read.
    float displayScale() const;

    // Resizes it as a user would, bringing repaintNeeded.
    void setSize(int width, int height);

    // Copies the rects of the buffer into the window and shows them; parts outside the buffer or the window are
    // left out. A minimised window, with nothing to show, takes nothing.
    void present(const base::PixelBuffer& buffer, std::span<const base::Rect> rects);

    // The pixel the window last got at x, y, as 0x00RRGGBB: for tests, as screenshots come from the buffer.
    base::Pixel shownPixel(int x, int y) const;

    // Called whenever Windows asks for the window's pixels (uncovered, or grown while the user drags an edge) and every
    // 10 ms during a drag, from inside Windows' handling on the main thread, where waitForEvents may not be running.
    // It should repaint whole and present.
    void setRepaint(std::function<void()> repaint);

    // Asks for the window's pixels as Windows does when uncovering it, through the same event: for tests.
    void expose();

    // Sleeps until at least one event, or until the timeout passes (then returns none). Without a timeout it waits
    // as long as it takes, which is what the main loop does.
    std::vector<WindowEvent> waitForEvents(std::optional<std::chrono::milliseconds> timeout = std::nullopt);

    // Ends a wait from any thread. Wakes before the next wait returns are one woken event.
    void wake();

    // Asks the window to close as its close button does, through the same event.
    void requestClose();

    // The input that arrived since the last call, in order.
    std::vector<InputEvent> takeInput();

    // Queues an input event as SDL queues a real one, through the same translation: for tests, and later for
    // commands that type and click into pages.
    void simulate(const InputEvent& event);

private:
    static bool watchEvent(void* self, SDL_Event* event);

    SDL_Window* window = nullptr;
    std::function<void()> repaint;
    // An exception thrown by repaint, which cannot cross SDL's C code: rethrown by the next wait.
    std::exception_ptr repaintFailure;
    std::vector<InputEvent> input;
    // simulate's texts: SDL's text event holds a pointer, so they live until the wait has read them.
    std::vector<std::unique_ptr<std::string>> simulatedTexts;
    std::uint32_t wakeEventType = 0;
    std::atomic<bool> wakePending = false;
};

} // namespace platform
