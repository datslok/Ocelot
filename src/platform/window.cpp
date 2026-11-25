#include "platform/window.h"

#include "base/pixel_buffer.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <stdexcept>
#include <string>

namespace platform {

namespace {

[[noreturn]] void throwSdlError(const std::string& what) {
    throw std::runtime_error(what + ": " + SDL_GetError());
}

using Clock = std::chrono::steady_clock;

// What is left of a wait, in the milliseconds SDL takes, rounded up so a wait never ends early.
Sint32 millisecondsUntil(Clock::time_point deadline) {
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
    return static_cast<Sint32>(std::clamp<long long>(left, 0, SDL_MAX_SINT32));
}

void addOnce(std::vector<WindowEvent>& events, WindowEvent event) {
    if (std::ranges::find(events, event) == events.end()) {
        events.push_back(event);
    }
}

} // namespace

void visit(WindowSettings& settings, core::SettingsVisitor& visitor) {
    const core::IntegerLimits side{
        .min = 100, .max = base::maxPixelBufferSide, .unit = "px", .applies = core::FieldApplies::AtStartup};
    visitor.field("Width", settings.width, side);
    visitor.field("Height", settings.height, side);
}

Window::Window(const WindowOptions& options) {
    // Before SDL_Init, or SDL calls timeBeginPeriod(1) for the whole run (docs/research/WINDOW.md).
    SDL_SetHint(SDL_HINT_TIMER_RESOLUTION, "0");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throwSdlError("SDL could not start");
    }
    wakeEventType = SDL_RegisterEvents(1);
    if (wakeEventType == 0) {
        SDL_Quit();
        throwSdlError("SDL has no event type left for waking");
    }
    const SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | (options.hidden ? SDL_WINDOW_HIDDEN : 0);
    window = SDL_CreateWindow(options.title.c_str(), options.width, options.height, flags);
    if (window == nullptr) {
        SDL_Quit();
        throwSdlError("The window could not open");
    }
}

Window::~Window() {
    SDL_DestroyWindow(window);
    SDL_Quit();
}

int Window::width() const {
    int width = 0;
    SDL_GetWindowSizeInPixels(window, &width, nullptr);
    return width;
}

int Window::height() const {
    int height = 0;
    SDL_GetWindowSizeInPixels(window, nullptr, &height);
    return height;
}

bool Window::isShown() const {
    return (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) == 0;
}

std::vector<WindowEvent> Window::waitForEvents(std::optional<std::chrono::milliseconds> timeout) {
    const std::optional<Clock::time_point> deadline = timeout ? std::optional(Clock::now() + *timeout) : std::nullopt;
    std::vector<WindowEvent> events;
    // SDL's own events (a new window's size, focus) wake the wait too; it sleeps again until one is ours.
    while (true) {
        SDL_Event event;
        bool got = deadline ? SDL_WaitEventTimeout(&event, millisecondsUntil(*deadline)) : SDL_WaitEvent(&event);
        while (got) {
            if (event.type == wakeEventType) {
                // Cleared before the caller takes its work, so a wake arriving meanwhile sends a new event.
                wakePending = false;
                addOnce(events, WindowEvent::woken);
            } else if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED || event.type == SDL_EVENT_QUIT) {
                // Closing the last window brings both; they are one request.
                addOnce(events, WindowEvent::closeRequested);
            }
            got = SDL_PollEvent(&event);
        }
        if (!events.empty() || (deadline && Clock::now() >= *deadline)) {
            return events;
        }
    }
}

void Window::wake() {
    if (wakePending.exchange(true)) {
        return;
    }
    SDL_Event event{};
    event.type = wakeEventType;
    if (!SDL_PushEvent(&event)) {
        // SDL's queue was full or the event filtered: the next wake tries again.
        wakePending = false;
    }
}

void Window::requestClose() {
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    event.window.windowID = SDL_GetWindowID(window);
    SDL_PushEvent(&event);
}

} // namespace platform
