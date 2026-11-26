#include "platform/mapped_file.h"

#include <windows.h>

#include <utility>

namespace platform {

namespace {

// Closes a handle when it goes out of scope: the view keeps the file and the mapping alive on its own, so neither
// handle is kept past open().
struct HandleCloser {
    HANDLE handle = INVALID_HANDLE_VALUE;

    ~HandleCloser() {
        if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
        }
    }
};

FileError errorOfLastCall() {
    const DWORD code = GetLastError();
    if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
        return FileError::NotFound;
    }
    return FileError::Unreadable;
}

} // namespace

std::string_view nameOf(FileError error) {
    switch (error) {
    case FileError::NotFound:
        return "NotFound";
    case FileError::Empty:
        return "Empty";
    case FileError::Unreadable:
        return "Unreadable";
    }
    return "unknown FileError";
}

MappedFile::MappedFile(const std::uint8_t* start, std::size_t length) : start(start), length(length) {}

// Opened for reading, others free to read it too (FILE_SHARE_READ); mapped whole, read-only. A file of no bytes
// cannot be mapped (CreateFileMapping refuses it), so it is an error of its own.
std::expected<MappedFile, FileError> MappedFile::open(const std::filesystem::path& path) {
    const HandleCloser file{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (file.handle == INVALID_HANDLE_VALUE) {
        return std::unexpected(errorOfLastCall());
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.handle, &size)) {
        return std::unexpected(FileError::Unreadable);
    }
    if (size.QuadPart == 0) {
        return std::unexpected(FileError::Empty);
    }
    const HandleCloser mapping{CreateFileMappingW(file.handle, nullptr, PAGE_READONLY, 0, 0, nullptr)};
    if (mapping.handle == nullptr) {
        return std::unexpected(FileError::Unreadable);
    }
    const void* view = MapViewOfFile(mapping.handle, FILE_MAP_READ, 0, 0, 0);
    if (view == nullptr) {
        return std::unexpected(FileError::Unreadable);
    }
    return MappedFile(static_cast<const std::uint8_t*>(view), static_cast<std::size_t>(size.QuadPart));
}

MappedFile::MappedFile(MappedFile&& other) noexcept
    : start(std::exchange(other.start, nullptr)), length(std::exchange(other.length, 0)) {}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        if (start != nullptr) {
            UnmapViewOfFile(start);
        }
        start = std::exchange(other.start, nullptr);
        length = std::exchange(other.length, 0);
    }
    return *this;
}

MappedFile::~MappedFile() {
    if (start != nullptr) {
        UnmapViewOfFile(start);
    }
}

} // namespace platform
