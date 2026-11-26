#pragma once

#include <filesystem>
#include <system_error>

namespace test {

// A folder of its own under the system's temp folder, emptied first and removed at the end of the test.
class TempFolder {
public:
    explicit TempFolder(const char* name) : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }

    ~TempFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }

    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    const std::filesystem::path path;
};

} // namespace test
