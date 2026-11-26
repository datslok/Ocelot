#include "test.h"

#include "base/hash.h"

#include <cstdint>
#include <string_view>

namespace {

std::uint64_t hashOf(std::string_view text) {
    base::Fnv1aHash hash;
    hash.addBytes(text.data(), text.size());
    return hash.value;
}

} // namespace

// The FNV authors' test vectors for FNV-1a 64 (http://www.isthe.com/chongo/tech/comp/fnv/).
TEST(fnv1aKnownValues) {
    CHECK_EQUAL(hashOf(""), 0xcbf29ce484222325ull);
    CHECK_EQUAL(hashOf("a"), 0xaf63dc4c8601ec8cull);
    CHECK_EQUAL(hashOf("foobar"), 0x85944171f73967e8ull);
}

// Little-endian, as every machine Ocelot is built for.
TEST(fnv1aNumbersAreTheirBytes) {
    base::Fnv1aHash byNumber;
    byNumber.add(std::uint16_t{0x6261});
    CHECK_EQUAL(byNumber.value, hashOf("ab"));
}
