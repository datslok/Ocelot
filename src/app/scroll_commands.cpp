#include "app/scroll_commands.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <system_error>

namespace app {

namespace {

constexpr int farthest = std::numeric_limits<int>::max();

// To int's range: no page reaches its end, so a number past it means as far as it goes.
int saturated(std::int64_t value) {
    return static_cast<int>(std::clamp<std::int64_t>(value, -farthest, farthest));
}

// Whole px as typed, a number past int64's range as far as it goes; nothing for text that is not wholly an integer.
std::optional<int> readPixels(const std::string& text) {
    std::int64_t value = 0;
    const char* end = text.data() + text.size();
    const std::from_chars_result result = std::from_chars(text.data(), end, value);
    if (result.ptr != end || text.empty()) {
        return std::nullopt;
    }
    if (result.ec == std::errc::result_out_of_range) {
        return text.front() == '-' ? -farthest : farthest;
    }
    if (result.ec != std::errc{}) {
        return std::nullopt;
    }
    return saturated(value);
}

// The two numbers scroll-to and scroll-by take.
std::optional<paint::PageOrigin> readPoint(const core::CommandArguments& arguments) {
    if (arguments.size() != 2) {
        return std::nullopt;
    }
    const std::optional<int> x = readPixels(arguments[0]);
    const std::optional<int> y = readPixels(arguments[1]);
    if (!x || !y) {
        return std::nullopt;
    }
    return paint::PageOrigin{.x = *x, .y = *y};
}

core::CommandReply scrolledTo(Picture& picture, paint::PageOrigin position) {
    picture.scrollTo(position);
    const paint::PageOrigin now = picture.scrollPosition();
    return core::commandOk("Scrolled to " + std::to_string(now.x) + ", " + std::to_string(now.y));
}

core::CommandReply scrolledBy(Picture& picture, paint::PageOrigin delta) {
    const paint::PageOrigin from = picture.scrollPosition();
    return scrolledTo(picture,
                      {.x = saturated(std::int64_t{from.x} + delta.x), .y = saturated(std::int64_t{from.y} + delta.y)});
}

// One step's direction: x and y each -1, 0 or 1.
std::optional<paint::PageOrigin> readDirection(const std::string& word) {
    if (word == "up") {
        return paint::PageOrigin{.x = 0, .y = -1};
    }
    if (word == "down") {
        return paint::PageOrigin{.x = 0, .y = 1};
    }
    if (word == "left") {
        return paint::PageOrigin{.x = -1, .y = 0};
    }
    if (word == "right") {
        return paint::PageOrigin{.x = 1, .y = 0};
    }
    return std::nullopt;
}

// How far a unit goes along an axis the window is length px long in. A page is truncated, at least 1 px, as
// Chromium's CalculatePageStep (cc/input/scroll_utils.cc).
std::optional<int> readStep(const std::string& unit, int length, const ScrollSettings& settings) {
    if (unit == "line") {
        return saturated(settings.lineStep);
    }
    if (unit == "page") {
        return std::max(static_cast<int>(length * settings.pageShare), 1);
    }
    if (unit == "document") {
        return farthest;
    }
    return std::nullopt;
}

core::CommandReply scrollCommand(Picture& picture, const ScrollSettings& settings,
                                 const core::CommandArguments& arguments) {
    const char* usage = "Usage: scroll <up|down|left|right> <line|page|document>";
    if (arguments.size() != 2) {
        return core::commandError(usage);
    }
    const std::optional<paint::PageOrigin> direction = readDirection(arguments[0]);
    const int length = direction && direction->x != 0 ? picture.pixels().width() : picture.pixels().height();
    const std::optional<int> step = readStep(arguments[1], length, settings);
    if (!direction || !step) {
        return core::commandError(usage);
    }
    return scrolledBy(picture, {.x = direction->x * *step, .y = direction->y * *step});
}

} // namespace

void addScrollCommands(core::CommandRegistry& registry, Picture& picture, const ScrollSettings& settings) {
    registry.add("scroll-to", "scroll-to <x> <y>",
                 "Scrolls the page so its point x, y in px is at the window's top-left, as far as it goes.",
                 [&picture](const core::CommandArguments& arguments) {
                     const std::optional<paint::PageOrigin> point = readPoint(arguments);
                     if (!point) {
                         return core::commandError("Usage: scroll-to <x> <y>, whole px");
                     }
                     if (!picture.hasPage()) {
                         return core::commandError("No page is shown");
                     }
                     return scrolledTo(picture, *point);
                 });
    registry.add("scroll-by", "scroll-by <dx> <dy>",
                 "Scrolls the page by dx, dy px, right and down positive, as far as it goes.",
                 [&picture](const core::CommandArguments& arguments) {
                     const std::optional<paint::PageOrigin> delta = readPoint(arguments);
                     if (!delta) {
                         return core::commandError("Usage: scroll-by <dx> <dy>, whole px");
                     }
                     if (!picture.hasPage()) {
                         return core::commandError("No page is shown");
                     }
                     return scrolledBy(picture, *delta);
                 });
    registry.add("scroll", "scroll <up|down|left|right> <line|page|document>",
                 "Scrolls the page a line, a page or to its end.",
                 [&picture, &settings](const core::CommandArguments& arguments) {
                     if (!picture.hasPage()) {
                         return core::commandError("No page is shown");
                     }
                     return scrollCommand(picture, settings, arguments);
                 });
}

} // namespace app
