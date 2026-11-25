#include "platform/window.h"

#include "base/pixel_buffer.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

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

std::uint8_t* surfaceAt(const SDL_Surface& surface, int x, int y) {
    return static_cast<std::uint8_t*>(surface.pixels) + static_cast<std::ptrdiff_t>(y) * surface.pitch +
           static_cast<std::ptrdiff_t>(x) * SDL_BYTESPERPIXEL(surface.format);
}

// Copies one rect, already inside both. Rows of our own format are copied here: SDL_ConvertPixels's same-format
// path copies height times the pitch in one go when both pitches match, as if the rect spanned whole rows, and
// overwrote pixels past a narrow rect. Other formats go through its blit, which keeps to the rect.
void copyRect(const base::PixelBuffer& buffer, base::Rect part, SDL_Surface& surface) {
    if (surface.format == SDL_PIXELFORMAT_XRGB8888) {
        const auto rowBytes = static_cast<std::size_t>(part.width) * sizeof(base::Pixel);
        for (int y = part.y; y < part.bottom(); ++y) {
            std::memcpy(surfaceAt(surface, part.x, y), buffer.row(y).data() + part.x, rowBytes);
        }
        return;
    }
    SDL_ConvertPixels(part.width, part.height, SDL_PIXELFORMAT_XRGB8888, buffer.row(part.y).data() + part.x,
                      buffer.width() * static_cast<int>(sizeof(base::Pixel)), surface.format,
                      surfaceAt(surface, part.x, part.y), surface.pitch);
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
    visitor.group("Background", [&] {
        const core::IntegerLimits channel{.min = 0, .max = 255};
        visitor.field("Red", settings.background.red, channel);
        visitor.field("Green", settings.background.green, channel);
        visitor.field("Blue", settings.background.blue, channel);
    });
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
    if (!SDL_AddEventWatch(watchEvent, this)) {
        SDL_DestroyWindow(window);
        SDL_Quit();
        throwSdlError("SDL could not watch the window's events");
    }
}

Window::~Window() {
    SDL_RemoveEventWatch(watchEvent, this);
    SDL_DestroyWindow(window);
    SDL_Quit();
}

// Every event SDL queues passes here first, on the thread that queues it (the pipe's thread for a wake). Only the
// live-resize expose (data1 = 1) is acted on, which SDL sends from its timer inside Windows' drag loop.
bool Window::watchEvent(void* self, SDL_Event* event) {
    auto& owner = *static_cast<Window*>(self);
    const bool liveResize = event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == 1 &&
                            event->window.windowID == SDL_GetWindowID(owner.window);
    if (liveResize && owner.liveRepaint && !owner.liveRepaintFailure) {
        try {
            owner.liveRepaint();
        } catch (...) {
            owner.liveRepaintFailure = std::current_exception();
        }
    }
    return true;
}

void Window::setLiveRepaint(std::function<void()> repaint) {
    liveRepaint = std::move(repaint);
}

float Window::displayScale() const {
    return SDL_GetWindowDisplayScale(window);
}

void Window::setSize(int width, int height) {
    SDL_SetWindowSize(window, width, height);
    SDL_SyncWindow(window);
}

void Window::present(const base::PixelBuffer& buffer, std::span<const base::Rect> rects) {
    // A new surface after each change of size: SDL drops the old one with its contents.
    SDL_Surface* surface = SDL_GetWindowSurface(window);
    if (surface == nullptr) {
        return;
    }
    const base::Rect area = base::intersection(buffer.bounds(), base::Rect{.width = surface->w, .height = surface->h});
    std::vector<SDL_Rect> shown;
    for (const base::Rect rect : rects) {
        const base::Rect part = base::intersection(rect, area);
        if (part.isEmpty()) {
            continue;
        }
        copyRect(buffer, part, *surface);
        shown.push_back(SDL_Rect{.x = part.x, .y = part.y, .w = part.width, .h = part.height});
    }
    if (!shown.empty()) {
        SDL_UpdateWindowSurfaceRects(window, shown.data(), static_cast<int>(shown.size()));
    }
}

base::Pixel Window::shownPixel(int x, int y) const {
    SDL_Surface* surface = SDL_GetWindowSurface(window);
    Uint8 red = 0;
    Uint8 green = 0;
    Uint8 blue = 0;
    if (surface == nullptr || !SDL_ReadSurfacePixel(surface, x, y, &red, &green, &blue, nullptr)) {
        throwSdlError("The window's pixel " + std::to_string(x) + ", " + std::to_string(y) + " cannot be read");
    }
    return base::rgb(red, green, blue);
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
        if (liveRepaintFailure) {
            std::rethrow_exception(std::exchange(liveRepaintFailure, nullptr));
        }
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
            } else if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || event.type == SDL_EVENT_WINDOW_EXPOSED ||
                       event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
                addOnce(events, WindowEvent::repaintNeeded);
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
