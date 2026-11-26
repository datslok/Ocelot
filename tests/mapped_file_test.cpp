#include "temp_folder.h"
#include "test.h"

#include "platform/mapped_file.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <utility>
#include <vector>

// Files mapped read-only: their bytes exactly, the mapping moved and undone, each error.

namespace {

void writeFile(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::string_view refusalOf(const std::filesystem::path& path) {
    const auto file = platform::MappedFile::open(path);
    return file ? "mapped" : platform::nameOf(file.error());
}

// Bytes of every value, over more than one 4 KB page.
std::vector<std::uint8_t> pagesOfBytes() {
    std::vector<std::uint8_t> bytes(10000);
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        bytes[index] = static_cast<std::uint8_t>(index * 7 + index / 256);
    }
    return bytes;
}

} // namespace

// The mapped bytes are the file's, every one; a path of letters past ASCII maps too.
TEST(mappedFileBytes) {
    const test::TempFolder folder("ocelot_mapped_file_bytes");
    const std::vector<std::uint8_t> bytes = pagesOfBytes();
    for (const std::filesystem::path& name :
         {std::filesystem::path("font.ttf"), std::filesystem::path(u8"f\u00f8nt.ttf")}) {
        writeFile(folder.path / name, bytes);
        const auto file = platform::MappedFile::open(folder.path / name);
        REQUIRE(file.has_value());
        CHECK(std::vector<std::uint8_t>(file->bytes().begin(), file->bytes().end()) == bytes);
    }
}

// Whether the file can be emptied, which Windows refuses while it is mapped ("a user-mapped section open"); deleting
// would not tell, as Windows 10 and 11 delete a mapped file's name and keep the mapping.
bool truncates(const std::filesystem::path& path) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    return file.is_open();
}

// A move hands the mapping on and leaves no bytes behind; a move onto a mapping unmaps the one it held; once the last
// owner is gone the file is unmapped.
TEST(mappedFileMovesAndUnmaps) {
    const test::TempFolder folder("ocelot_mapped_file_moves");
    const std::filesystem::path first = folder.path / "first.ttf";
    const std::filesystem::path second = folder.path / "second.ttf";
    writeFile(first, pagesOfBytes());
    writeFile(second, {1, 2, 3});
    {
        auto file = platform::MappedFile::open(first);
        REQUIRE(file.has_value());
        platform::MappedFile moved = std::move(*file);
        CHECK(file->bytes().empty());
        CHECK_EQUAL(moved.bytes().size(), 10000u);
        CHECK(!truncates(first));
        auto other = platform::MappedFile::open(second);
        REQUIRE(other.has_value());
        moved = std::move(*other);
        CHECK_EQUAL(moved.bytes().size(), 3u);
        CHECK_EQUAL(moved.bytes()[1], 2);
        CHECK(truncates(first));
        CHECK(!truncates(second));
    }
    CHECK(truncates(second));
}

// No file, a folder on the way missing, a file of no bytes, a folder.
TEST(mappedFileErrors) {
    const test::TempFolder folder("ocelot_mapped_file_errors");
    CHECK_EQUAL(refusalOf(folder.path / "missing.ttf"), "NotFound");
    CHECK_EQUAL(refusalOf(folder.path / "missing" / "font.ttf"), "NotFound");
    writeFile(folder.path / "empty.ttf", {});
    CHECK_EQUAL(refusalOf(folder.path / "empty.ttf"), "Empty");
    CHECK_EQUAL(refusalOf(folder.path), "Unreadable");
    writeFile(folder.path / "one.ttf", {42});
    CHECK_EQUAL(refusalOf(folder.path / "one.ttf"), "mapped");
}
