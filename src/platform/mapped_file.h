#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string_view>

namespace platform {

// Why a file could not be mapped.
enum class FileError {
    // No file at the path, or a folder on its way missing.
    NotFound,
    // A file of no bytes: Windows maps none.
    Empty,
    // Anything else: a folder, no permission, locked by another program, a read error.
    Unreadable,
};

std::string_view nameOf(FileError error);

// A file mapped read-only into memory: the OS reads a page in when it is first touched and may drop it again, the
// pages shared with every program mapping the file, so a font costs only the pages its reader touches
// (docs/research/FONTS.md, as FreeType and Skia read fonts). Unmapped when destroyed; the bytes must not be used past
// it. A file whose disk goes away while mapped (a network drive) faults when read, so only local files are mapped.
class MappedFile {
public:
    static std::expected<MappedFile, FileError> open(const std::filesystem::path& path);

    MappedFile(MappedFile&& other) noexcept;
    MappedFile& operator=(MappedFile&& other) noexcept;
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;
    ~MappedFile();

    // The file's bytes; none once moved from.
    std::span<const std::uint8_t> bytes() const {
        return {start, length};
    }

private:
    MappedFile(const std::uint8_t* start, std::size_t length);

    const std::uint8_t* start = nullptr;
    std::size_t length = 0;
};

} // namespace platform
