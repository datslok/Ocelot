#include "app/write_file.h"

#include <fstream>

namespace app {

bool writeFile(const std::string& path, std::string_view bytes) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return file.good();
}

bool writeFile(const std::string& path, std::span<const std::uint8_t> bytes) {
    // Reading bytes through char is allowed for any object, so the view is the same bytes.
    return writeFile(path, std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

} // namespace app
