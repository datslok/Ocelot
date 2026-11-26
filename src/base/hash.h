#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace base {

/*
 * FNV-1a (Fowler, Noll and Vo), 64-bit, from GameEngine's core/hash.h: each byte mixed in with an exclusive or, then
 * spread by a multiplication with a large prime. Not for security (collisions are easy to make on purpose); for cache
 * keys, where it gives the same hash on every run, unlike hashing an address.
 *
 * Numbers are hashed by their exact bits. Hash a struct field by field, never as one block of memory: the padding
 * bytes between fields hold anything.
 */
struct Fnv1aHash {
    static constexpr std::uint64_t offsetBasis = 14695981039346656037ull;
    static constexpr std::uint64_t prime = 1099511628211ull;

    std::uint64_t value = offsetBasis;

    void addBytes(const void* data, std::size_t byteCount) {
        const unsigned char* bytes = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0; i < byteCount; ++i) {
            value = (value ^ bytes[i]) * prime;
        }
    }

    // One number or flag, by its bits (a bool as one byte, 0 or 1).
    template <typename Number>
        requires std::is_arithmetic_v<Number>
    void add(Number number) {
        addBytes(&number, sizeof(number));
    }
};

} // namespace base
