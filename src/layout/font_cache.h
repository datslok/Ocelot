#pragma once

#include "css/computed_style.h"
#include "text/loaded_face.h"

#include <array>
#include <cstddef>
#include <memory>

namespace layout {

// Which face of which generic family a style asks for.
struct FaceKey {
    css::GenericFamily family = css::GenericFamily::serif;
    bool bold = false;
    bool italic = false;

    bool operator==(const FaceKey&) const = default;
};

// https://drafts.csswg.org/css-fonts-4/#font-style-matching with a family's regular (400) and bold (700) faces, the
// system fonts' four: step 4 takes bold for a weight over 500, else regular; italic for italic.
FaceKey faceKeyFor(const css::InheritedStyle& style);

// Where faces' files come from: the system's fonts (app/system_font_files.h), or a test's. Null for a face it does not
// have.
class FontFileSource {
public:
    virtual ~FontFileSource() = default;
    virtual std::unique_ptr<text::FontFile> open(const FaceKey& key) = 0;
};

/*
 * The faces a page's text uses, each opened from the source the first time it is asked for and shared after, each
 * with its own id for the glyph cache. A face the source lacks falls back to the faces there are, as matching would
 * with only them: the regular weight, then the upright style, then serif; bold and italic synthesis come later.
 * Cost: at most 12 faces, each opened once (a system font mapped, not read). The source must outlive it.
 */
class FontCache {
public:
    explicit FontCache(FontFileSource& fileSource);

    // Null only when no fallback has a face either.
    text::LoadedFace* face(const FaceKey& key);

    // The face opened with this id (text::LoadedFace::drawn()), as a display list names it; null when there is none.
    text::LoadedFace* faceWithId(text::FaceId id) const;

private:
    static constexpr std::size_t faceCount = 12;

    // The face itself, opened once whether or not the source has it.
    text::LoadedFace* exactFace(const FaceKey& key);

    FontFileSource& source;
    std::array<std::unique_ptr<text::LoadedFace>, faceCount> faces;
    std::array<bool, faceCount> asked{};
};

} // namespace layout
