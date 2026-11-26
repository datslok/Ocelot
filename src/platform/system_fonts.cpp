#include "platform/system_fonts.h"

// initguid.h first, so the headers after it define the interface IDs they name rather than only declare them.
#include <initguid.h>

#include <windows.h>

#include <dwrite_3.h>

#include <algorithm>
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

} // namespace

// DirectWrite's shared factory, which reads the system's font cache rather than every file, and its system font set
// (Windows 10 on), which lists file references without making a font object for each face, as the older
// IDWriteFontCollection would: Chromium's notes call that costly (docs/research/FONTS.md). A variable font's named
// instances are listed as faces of one file and index, so the list is made unique.
std::vector<SystemFontFace> listSystemFonts() {
    std::vector<SystemFontFace> faces;
    ComReference<IDWriteFactory3> factory;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, IID_IDWriteFactory3,
                                   reinterpret_cast<IUnknown**>(factory.out())))) {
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

} // namespace platform
