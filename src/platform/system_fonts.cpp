#include "platform/system_fonts.h"

// initguid.h first, so the headers after it define the interface IDs they name rather than only declare them.
#include <initguid.h>

#include <windows.h>

#include <dwrite_3.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>
#include <string>
#include <utility>

namespace platform {

namespace {

// Holds one COM reference and releases it when it goes out of scope.
template <typename Interface>
class ComReference {
public:
    ComReference() = default;
    ComReference(const ComReference&) = delete;
    ComReference& operator=(const ComReference&) = delete;
    ~ComReference() {
        if (pointer != nullptr) {
            pointer->Release();
        }
    }

    Interface* operator->() const {
        return pointer;
    }

    Interface* get() const {
        return pointer;
    }

    // Where a call that hands out a reference writes it.
    Interface** out() {
        return &pointer;
    }

    void** outVoid() {
        return reinterpret_cast<void**>(&pointer);
    }

private:
    Interface* pointer = nullptr;
};

// The path of a font file the local loader reads: other loaders (a font from memory, a downloadable one) have none.
std::optional<std::filesystem::path> localPath(IDWriteFontFile* file) {
    ComReference<IDWriteFontFileLoader> loader;
    if (FAILED(file->GetLoader(loader.out()))) {
        return std::nullopt;
    }
    ComReference<IDWriteLocalFontFileLoader> localLoader;
    if (FAILED(loader->QueryInterface(IID_IDWriteLocalFontFileLoader, localLoader.outVoid()))) {
        return std::nullopt;
    }
    const void* key = nullptr;
    UINT32 keySize = 0;
    UINT32 length = 0;
    if (FAILED(file->GetReferenceKey(&key, &keySize)) ||
        FAILED(localLoader->GetFilePathLengthFromKey(key, keySize, &length))) {
        return std::nullopt;
    }
    std::wstring path(length + 1, L'\0');
    if (FAILED(localLoader->GetFilePathFromKey(key, keySize, path.data(), length + 1))) {
        return std::nullopt;
    }
    path.resize(length);
    return std::filesystem::path(path);
}

// The face at the index of the font set, if it is a file on this machine's disks. The font set also lists fonts
// Windows would download first (DWRITE_LOCALITY_REMOTE); their files have a remote loader, not the local one, so
// localPath leaves them out with no locality check of its own.
std::optional<SystemFontFace> faceAt(IDWriteFontSet* fontSet, UINT32 index) {
    ComReference<IDWriteFontFaceReference> reference;
    if (FAILED(fontSet->GetFontFaceReference(index, reference.out()))) {
        return std::nullopt;
    }
    ComReference<IDWriteFontFile> file;
    if (FAILED(reference->GetFontFile(file.out()))) {
        return std::nullopt;
    }
    const auto path = localPath(file.get());
    if (!path) {
        return std::nullopt;
    }
    return SystemFontFace{.path = *path, .faceIndex = reference->GetFontFaceIndex()};
}

// DirectWrite's shared factory, which reads the system's font cache rather than every file.
bool createFactory(ComReference<IDWriteFactory3>& factory) {
    return SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, IID_IDWriteFactory3,
                                         reinterpret_cast<IUnknown**>(factory.out())));
}

} // namespace

// The shared factory's system font set (Windows 10 on), which lists file references without making a font object for
// each face, as the older IDWriteFontCollection would: Chromium's notes call that costly (docs/research/FONTS.md). A
// variable font's named instances are listed as faces of one file and index, so the list is made unique.
std::vector<SystemFontFace> listSystemFonts() {
    std::vector<SystemFontFace> faces;
    ComReference<IDWriteFactory3> factory;
    if (!createFactory(factory)) {
        return faces;
    }
    ComReference<IDWriteFontSet> fontSet;
    if (FAILED(factory->GetSystemFontSet(fontSet.out()))) {
        return faces;
    }
    const UINT32 count = fontSet->GetFontCount();
    faces.reserve(count);
    for (UINT32 index = 0; index < count; ++index) {
        if (auto face = faceAt(fontSet.get(), index)) {
            faces.push_back(std::move(*face));
        }
    }
    std::ranges::sort(faces);
    const auto repeated = std::ranges::unique(faces);
    faces.erase(repeated.begin(), repeated.end());
    return faces;
}

std::optional<SystemFontFace> findSystemFont(std::string_view fileName) {
    const auto lowered = [](unsigned char character) { return static_cast<char>(std::tolower(character)); };
    for (const SystemFontFace& face : listSystemFonts()) {
        const std::u8string name = face.path.filename().u8string();
        if (std::ranges::equal(name, fileName, {}, lowered, lowered)) {
            return face;
        }
    }
    return std::nullopt;
}

std::optional<SystemFontFace> findDefaultFont(DefaultFamily family, bool bold, bool italic) {
    // Regular, italic, bold, bold italic: each family's four files, by Windows' names.
    constexpr std::array<std::array<std::string_view, 4>, 3> files = {{
        {"times.ttf", "timesi.ttf", "timesbd.ttf", "timesbi.ttf"},
        {"arial.ttf", "ariali.ttf", "arialbd.ttf", "arialbi.ttf"},
        {"consola.ttf", "consolai.ttf", "consolab.ttf", "consolaz.ttf"},
    }};
    const std::size_t face = (bold ? 2 : 0) + (italic ? 1 : 0);
    return findSystemFont(files[static_cast<std::size_t>(family)][face]);
}

// The face made from its file as DirectWrite would draw it, no simulations: a variable font's default instance, as
// our parser reads it.
std::optional<DirectWriteLineMetrics> directWriteLineMetrics(const SystemFontFace& face) {
    ComReference<IDWriteFactory3> factory;
    if (!createFactory(factory)) {
        return std::nullopt;
    }
    ComReference<IDWriteFontFile> file;
    if (FAILED(factory->CreateFontFileReference(face.path.c_str(), nullptr, file.out()))) {
        return std::nullopt;
    }
    BOOL supported = FALSE;
    DWRITE_FONT_FILE_TYPE fileType{};
    DWRITE_FONT_FACE_TYPE faceType{};
    UINT32 faceCount = 0;
    if (FAILED(file->Analyze(&supported, &fileType, &faceType, &faceCount)) || !supported) {
        return std::nullopt;
    }
    IDWriteFontFile* files[] = {file.get()};
    ComReference<IDWriteFontFace> fontFace;
    if (FAILED(factory->CreateFontFace(faceType, 1, files, face.faceIndex, DWRITE_FONT_SIMULATIONS_NONE,
                                       fontFace.out()))) {
        return std::nullopt;
    }
    DWRITE_FONT_METRICS metrics{};
    fontFace->GetMetrics(&metrics);
    return DirectWriteLineMetrics{.designUnitsPerEm = metrics.designUnitsPerEm,
                                  .ascent = metrics.ascent,
                                  .descent = metrics.descent,
                                  .lineGap = metrics.lineGap};
}

} // namespace platform
