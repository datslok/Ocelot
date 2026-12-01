#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace app {

// Writes bytes to a file as they are, replacing it: binary, so no OS turns LF into CRLF. False when it can't, as for
// a missing folder. The screenshot command's and --dump's way out.
bool writeFile(const std::string& path, std::string_view bytes);
bool writeFile(const std::string& path, std::span<const std::uint8_t> bytes);

} // namespace app
