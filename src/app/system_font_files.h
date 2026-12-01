#pragma once

#include "layout/font_cache.h"
#include "platform/system_fonts.h"

#include <memory>

namespace app {

// The face's file mapped, not read; null when it cannot be.
std::unique_ptr<text::FontFile> mapFontFile(const platform::SystemFontFace& face);

// The system's default fonts as a font cache's source: each face's file mapped, not read (platform::findDefaultFont).
class SystemFontFiles final : public layout::FontFileSource {
public:
    std::unique_ptr<text::FontFile> open(const layout::FaceKey& key) override;
};

} // namespace app
