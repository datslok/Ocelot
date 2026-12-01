#include "ahem_font_files.h"

#include "test.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace test {

namespace {

class BytesFontFile final : public text::FontFile {
public:
    explicit BytesFontFile(const std::string& bytes) : data(bytes.begin(), bytes.end()) {}

    std::span<const std::uint8_t> bytes() const override {
        return data;
    }

private:
    std::vector<std::uint8_t> data;
};

} // namespace

std::unique_ptr<text::FontFile> AhemFontFiles::open(const layout::FaceKey&) {
    return std::make_unique<BytesFontFile>(readSourceFile("build/third_party/fonts/Ahem/Ahem.ttf"));
}

} // namespace test
