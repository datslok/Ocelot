#pragma once

#include <concepts>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// Our own small test framework: tests register themselves, checks keep going after a failure and print both values.
namespace test {

using TestFunction = void (*)();

struct Test {
    std::string_view name;
    TestFunction function;
    std::string_view file;
    int line;
};

// What one test run produced: a message per failed check, empty when it passed.
struct Outcome {
    std::vector<std::string> failures;
};

// Inside a function, so it exists before any file's tests register (globals across files start in no fixed order).
std::vector<Test>& allTests();

// TEST makes one of these per test: a global whose constructor adds the test to allTests() before main runs.
struct Registrar {
    Registrar(std::string_view name, TestFunction function, std::string_view file, int line);
};

// Thrown by a failed REQUIRE to stop the current test; the runner catches it and goes on to the next.
struct RequireFailed {};

// Runs one test and collects its failures. Tests of the framework call it too, on bodies meant to fail.
Outcome runTest(const Test& test);

void recordFailure(std::string_view file, int line, std::string_view message);

// A file of the repo, by its path from the repo root (tests/data/...), wherever tests.exe was started from: the build
// names the repo folder in OCELOT_SOURCE_DIR. Throws when the file cannot be read, which fails the test.
std::string readSourceFile(std::string_view pathFromRoot);

template <typename T>
concept character = std::same_as<T, char> || std::same_as<T, char8_t> || std::same_as<T, char16_t> ||
                    std::same_as<T, char32_t> || std::same_as<T, wchar_t>;

template <typename T>
concept cString = std::same_as<std::decay_t<T>, const char*> || std::same_as<std::decay_t<T>, char*>;

template <typename T>
concept plainInteger = std::integral<T> && !std::same_as<T, bool> && !character<T>;

template <character T>
std::uint32_t codeOf(T value) {
    return static_cast<std::uint32_t>(static_cast<std::make_unsigned_t<T>>(value));
}

// What a value is compared as: characters as their code, C strings as text (not as pointers), anything else as is.
template <typename T>
decltype(auto) comparable(const T& value) {
    if constexpr (character<T>) {
        return codeOf(value);
    } else if constexpr (cString<T>) {
        return std::string_view(value);
    } else {
        return (value);
    }
}

// Integers of mixed signs compare by value (-1 is not 4294967295), which plain == gets wrong.
template <typename A, typename B>
bool equal(const A& a, const B& b) {
    if constexpr (plainInteger<A> && plainInteger<B>) {
        return std::cmp_equal(a, b);
    } else {
        return a == b;
    }
}

// Text is quoted with escapes shown, so a stray space or newline is visible; code points print as U+00E9.
template <typename T>
std::string printable(const T& value) {
    if constexpr (cString<T>) {
        return std::format("{:?}", std::string_view(value));
    } else if constexpr (std::same_as<T, std::string> || std::same_as<T, std::string_view> || std::same_as<T, char>) {
        return std::format("{:?}", value);
    } else if constexpr (character<T>) {
        return std::format("U+{:04X}", codeOf(value));
    } else if constexpr (std::same_as<T, std::u32string>) {
        // Decoded text prints code by code: a run of U+FFFD has to be countable, which printed glyphs are not.
        std::string list = "[";
        for (char32_t codePoint : value) {
            list += (list.size() > 1 ? " " : "") + printable(codePoint);
        }
        return list + "]";
    } else if constexpr (std::formattable<T, char>) {
        return std::format("{}", value);
    } else {
        return "(no printable form)";
    }
}

inline bool check(bool condition, std::string_view expression, std::string_view file, int line) {
    if (!condition) {
        recordFailure(file, line, std::format("{} failed", expression));
    }
    return condition;
}

template <typename A, typename E>
bool checkEqual(const A& actual, const E& expected, std::string_view expression, std::string_view file, int line) {
    if (equal(comparable(actual), comparable(expected))) {
        return true;
    }
    recordFailure(file, line, std::format("{} failed: {} != {}", expression, printable(actual), printable(expected)));
    return false;
}

} // namespace test

#define TEST(name)                                                                                                     \
    static void name();                                                                                                \
    static ::test::Registrar name##Registrar{#name, name, __FILE__, __LINE__};                                         \
    static void name()

#define CHECK(condition) ::test::check(static_cast<bool>(condition), "CHECK(" #condition ")", __FILE__, __LINE__)

#define CHECK_EQUAL(actual, expected)                                                                                  \
    ::test::checkEqual((actual), (expected), "CHECK_EQUAL(" #actual ", " #expected ")", __FILE__, __LINE__)

#define REQUIRE(condition)                                                                                             \
    do {                                                                                                               \
        if (!CHECK(condition)) {                                                                                       \
            throw ::test::RequireFailed{};                                                                             \
        }                                                                                                              \
    } while (false)

#define REQUIRE_EQUAL(actual, expected)                                                                                \
    do {                                                                                                               \
        if (!CHECK_EQUAL(actual, expected)) {                                                                          \
            throw ::test::RequireFailed{};                                                                             \
        }                                                                                                              \
    } while (false)
