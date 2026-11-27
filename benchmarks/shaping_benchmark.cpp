#include "median_seconds.h"

#include "base/byte_view.h"
#include "base/utf16.h"
#include "platform/system_fonts.h"
#include "tests/harfbuzz_shaper.h"
#include "text/character_map.h"
#include "text/character_map_cache.h"
#include "text/font.h"
#include "text/glyph_buffer.h"
#include "text/glyph_data.h"
#include "text/glyph_definitions.h"
#include "text/glyph_properties_cache.h"
#include "text/grapheme_clusters.h"
#include "text/kerning.h"
#include "text/lookup_plan.h"
#include "text/shaper.h"
#include "text/shaping_glyph.h"
#include "text/substitution.h"
#include "unicode/default_ignorable_code_point.h"

#include <hb.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// shaping_benchmark: nanoseconds a character to shape Latin text, kerning alone and with Latin's substitutions, ours
// and HarfBuzz's, so substitution's own cost is the difference (docs/architecture/shaping.md, "Speed"). A measuring
// tool, not the engine: it reads the OS clock directly, as the test runner does.

namespace {

constexpr int rounds = 5;
// Characters shaped a round, so each round lasts long enough for the clock.
constexpr std::size_t charactersARound = 200000;
// The faces shown by name; the rest only in the slowest list.
constexpr std::string_view namedFiles[] = {"segoeui.ttf", "calibri.ttf", "times.ttf", "arial.ttf", "georgia.ttf"};
// How many of the other faces are listed, slowest substitution against HarfBuzz's first.
constexpr std::size_t slowestShown = 8;

struct Text {
    std::string_view name;
    std::u16string text;
};

// Three kinds of Latin text: prose, ligatures, letters with combining marks. Each is a list of short lines joined,
// never adjacent literals, which clang-format splits apart.
std::u16string joined(std::initializer_list<std::u16string_view> lines) {
    std::u16string text;
    for (const std::u16string_view line : lines) {
        text += line;
    }
    return text;
}

std::vector<Text> benchmarkTexts() {
    return {
        {.name = "english",
         .text = joined({
             u"The quick brown fox jumps over the lazy dog. Shaping turns characters into glyphs: ",
             u"each one found in the font's character map, then substituted and kerned, so a line ",
             u"of text can be measured and drawn. Most text on the web is short runs like this one, ",
             u"a sentence or two between tags.",
         })},
        {.name = "ligatures",
         .text = joined({
             u"fi fl ffi ffl ff ft fj st ct Th office affluent effect fjord official difficult flight ",
             u"fifty waffle shuffle traffic fluffy chiffon affirm suffix efficient flourish",
         })},
        {.name = "marks",
         .text = joined({
             u"cafe\u0301 nai\u0308ve re\u0301sume\u0301 Ha\u0300 No\u0323i tie\u0302\u0301ng ",
             u"Vie\u0323\u0302t pin\u0303a ja\u0308hrlich Z\u030Cizkov o\u0328 a\u030A e\u0304 i\u0306 u\u030B",
         })},
    };
}

bool isNamed(const std::string& file) {
    return file == "dejavusans.ttf" || std::ranges::find(namedFiles, file) != std::end(namedFiles);
}

struct NamedFont {
    std::string file;
    std::vector<std::uint8_t> bytes;
    std::uint32_t faceIndex = 0;
};

std::vector<std::uint8_t> fileBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::string lowercaseFileName(const std::filesystem::path& path) {
    std::string file = path.filename().string();
    std::ranges::transform(file, file.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return file;
}

// DejaVu Sans, then every system face, each file read once.
std::vector<NamedFont> benchmarkFonts() {
    std::vector<NamedFont> fonts;
    const std::filesystem::path dejaVu = std::filesystem::path(OCELOT_SOURCE_DIR) /
                                         "build/third_party/fonts/DejaVu/dejavu-sans-ttf-2.37/ttf/DejaVuSans.ttf";
    if (std::filesystem::exists(dejaVu)) {
        fonts.push_back({.file = "dejavusans.ttf", .bytes = fileBytes(dejaVu)});
    }
    for (const platform::SystemFontFace& face : platform::listSystemFonts()) {
        std::string file = lowercaseFileName(face.path);
        if (face.faceIndex != 0) {
            file += "#" + std::to_string(face.faceIndex);
        }
        fonts.push_back({.file = file, .bytes = fileBytes(face.path), .faceIndex = face.faceIndex});
    }
    return fonts;
}

template <typename T, void (*destroy)(T*)>
struct Destroyer {
    void operator()(T* pointer) const {
        destroy(pointer);
    }
};

// HarfBuzz set up once a face, as a browser keeps it: only the buffer's contents change between runs.
class HarfBuzzRunner {
public:
    HarfBuzzRunner(const NamedFont& named, std::string_view features)
        : blob(hb_blob_create(reinterpret_cast<const char*>(named.bytes.data()),
                              static_cast<unsigned>(named.bytes.size()), HB_MEMORY_MODE_READONLY, nullptr, nullptr)),
          face(hb_face_create(blob.get(), named.faceIndex)), font(hb_font_create(face.get())),
          buffer(hb_buffer_create()) {
        std::size_t start = 0;
        while (start < features.size()) {
            const std::size_t end = std::min(features.find(',', start), features.size());
            hb_feature_t feature;
            if (hb_feature_from_string(features.data() + start, static_cast<int>(end - start), &feature)) {
                parsed.push_back(feature);
            }
            start = end + 1;
        }
    }

    unsigned shape(std::u16string_view text) {
        hb_buffer_clear_contents(buffer.get());
        hb_buffer_add_utf16(buffer.get(), reinterpret_cast<const std::uint16_t*>(text.data()),
                            static_cast<int>(text.size()), 0, static_cast<int>(text.size()));
        hb_buffer_set_direction(buffer.get(), HB_DIRECTION_LTR);
        hb_buffer_set_script(buffer.get(), HB_SCRIPT_LATIN);
        hb_buffer_set_language(buffer.get(), hb_language_from_string("en", -1));
        hb_shape(font.get(), buffer.get(), parsed.data(), static_cast<unsigned>(parsed.size()));
        return hb_buffer_get_length(buffer.get());
    }

private:
    std::unique_ptr<hb_blob_t, Destroyer<hb_blob_t, hb_blob_destroy>> blob;
    std::unique_ptr<hb_face_t, Destroyer<hb_face_t, hb_face_destroy>> face;
    std::unique_ptr<hb_font_t, Destroyer<hb_font_t, hb_font_destroy>> font;
    std::unique_ptr<hb_buffer_t, Destroyer<hb_buffer_t, hb_buffer_destroy>> buffer;
    std::vector<hb_feature_t> parsed;
};

// Nanoseconds a character for shape(text), run over and over for a round's characters.
template <typename Shape>
double nanosecondsACharacter(std::u16string_view text, std::size_t& checksum, Shape shape) {
    const std::size_t runs = std::max<std::size_t>(1, charactersARound / std::max<std::size_t>(1, text.size()));
    const double seconds = benchmark::medianSeconds(rounds, [&] {
        for (std::size_t run = 0; run < runs; ++run) {
            checksum += shape(text);
        }
    });
    return seconds * 1e9 / static_cast<double>(runs * text.size());
}

// One face and text: kerning alone and with substitutions, ours then HarfBuzz's.
struct Times {
    double oursKerning = 0;
    double oursSubstituting = 0;
    double harfBuzzKerning = 0;
    double harfBuzzSubstituting = 0;

    double oursSubstitution() const {
        return oursSubstituting - oursKerning;
    }
    double harfBuzzSubstitution() const {
        return harfBuzzSubstituting - harfBuzzKerning;
    }
};

struct FaceShapers {
    text::Shaper kerning;
    text::Shaper substituting;
    std::size_t lookups = 0;
};

std::optional<FaceShapers> shapersFor(const text::Font& font) {
    const std::uint32_t latin = text::tagOf("latn");
    const std::uint32_t english = text::tagOf("ENG ");
    auto kerning = text::Shaper::read(font, latin, english, {});
    auto substituting = text::Shaper::read(font, latin, english, text::latinSubstitutionFeatures);
    if (!kerning || !substituting) {
        return std::nullopt;
    }
    const std::size_t lookups =
        text::Substitution::read(font, latin, english, text::latinSubstitutionFeatures).lookupCount();
    return FaceShapers{.kerning = std::move(*kerning), .substituting = std::move(*substituting), .lookups = lookups};
}

Times timesFor(const NamedFont& named, FaceShapers& shapers, std::u16string_view text, std::size_t& checksum) {
    std::vector<text::ShapedGlyph> out;
    HarfBuzzRunner harfBuzzKerning(named, test::kerningOnly);
    HarfBuzzRunner harfBuzzSubstituting(named, test::latinSubstitutions);
    const auto ours = [&](text::Shaper& shaper) {
        return [&](std::u16string_view run) {
            shaper.shape(run, out);
            return out.size();
        };
    };
    return {
        .oursKerning = nanosecondsACharacter(text, checksum, ours(shapers.kerning)),
        .oursSubstituting = nanosecondsACharacter(text, checksum, ours(shapers.substituting)),
        .harfBuzzKerning = nanosecondsACharacter(text, checksum, [&](auto run) { return harfBuzzKerning.shape(run); }),
        .harfBuzzSubstituting =
            nanosecondsACharacter(text, checksum, [&](auto run) { return harfBuzzSubstituting.shape(run); }),
    };
}

void printHeader() {
    std::printf("%-18s %-9s %7s %8s %8s %8s %8s %8s %8s %6s\n", "face", "text", "lookups", "ours:k", "ours:k+s", "hb:k",
                "hb:k+s", "ours:s", "hb:s", "s/hb");
}

void printRow(const std::string& face, std::string_view textName, std::size_t lookups, const Times& times) {
    const double ratio = times.harfBuzzSubstitution() > 0 ? times.oursSubstitution() / times.harfBuzzSubstitution() : 0;
    std::printf("%-18s %-9.*s %7zu %8.1f %8.1f %8.1f %8.1f %8.1f %8.1f %6.2f\n", face.c_str(),
                static_cast<int>(textName.size()), textName.data(), lookups, times.oursKerning, times.oursSubstituting,
                times.harfBuzzKerning, times.harfBuzzSubstituting, times.oursSubstitution(),
                times.harfBuzzSubstitution(), ratio);
}

struct FaceResult {
    std::string face;
    std::string_view textName;
    std::size_t lookups = 0;
    Times times;
};

// Substitution's cost as the run grows: the English text repeated and cut to each length, in one face.
void printGrowth(const NamedFont& named, FaceShapers& shapers, std::u16string_view english, std::size_t& checksum) {
    std::printf("\nGrowth, %s, english repeated (ns a character):\n%8s %8s %8s %8s %8s\n", named.file.c_str(), "chars",
                "ours:k", "ours:k+s", "hb:k", "hb:k+s");
    for (const std::size_t length : {10, 100, 1000, 10000}) {
        std::u16string text;
        while (text.size() < length) {
            text += english;
        }
        text.resize(length);
        const Times times = timesFor(named, shapers, text, checksum);
        std::printf("%8zu %8.1f %8.1f %8.1f %8.1f\n", length, times.oursKerning, times.oursSubstituting,
                    times.harfBuzzKerning, times.harfBuzzSubstituting);
    }
}

// The text's code points and, for each, its glyph, cluster and classes as Shaper::shape gives them before substitution.
struct PreparedRun {
    std::vector<char32_t> codePoints;
    std::vector<text::ShapingGlyph> glyphs;
};

PreparedRun prepare(std::u16string_view text, const text::CharacterMap& map,
                    const text::GlyphDefinitions& definitions) {
    PreparedRun run;
    text::GlyphPropertiesCache properties;
    for (std::size_t position = 0; position < text.size();) {
        const base::CodePointRead read = base::codePointAt(text, position);
        const bool ignorable = unicode::isDefaultIgnorableCodePoint(read.codePoint);
        const std::uint16_t glyph = map.glyphFor(read.codePoint);
        run.codePoints.push_back(read.codePoint);
        run.glyphs.push_back({
            .glyph = glyph,
            .cluster = static_cast<std::uint32_t>(position),
            .codePoint = read.codePoint,
            .defaultIgnorable = ignorable,
            .properties = properties.propertiesOf(definitions, glyph, read.codePoint, ignorable),
        });
        position += read.length;
    }
    return run;
}

// The pieces of one face a stage needs, read once.
struct FaceParts {
    text::CharacterMap map;
    text::GlyphData glyphData;
    text::Substitution substitution;
    text::Kerning kerning;
    text::Shaper shaper;
    // The shaper's own caches, which the cmap and classes stages read through as it does.
    text::CharacterMapCache glyphCache;
    text::GlyphPropertiesCache properties;
};

FaceParts partsOf(const text::Font& font) {
    const std::uint32_t latin = text::tagOf("latn");
    const std::uint32_t english = text::tagOf("ENG ");
    return {
        .map = text::readCharacterMap(font).value(),
        .glyphData = text::GlyphData::read(font).value(),
        .substitution = text::Substitution::read(font, latin, english, text::latinSubstitutionFeatures),
        .kerning = text::Kerning::read(font, latin, english),
        .shaper = text::Shaper::read(font, latin, english, text::latinSubstitutionFeatures).value(),
        .glyphCache = {},
        .properties = {},
    };
}

// Each stage of Shaper::shape alone over the same text, through the functions it calls: what each costs a character,
// against the whole. Substitution's time includes copying its input back each run, a small part of it.
void printStages(const NamedFont& named, const text::Font& font, std::u16string_view text, std::size_t& checksum) {
    FaceParts parts = partsOf(font);
    const text::GlyphDefinitions& definitions = parts.kerning.glyphDefinitions();
    const PreparedRun prepared = prepare(text, parts.map, definitions);
    text::GlyphBuffer substitutedBuffer;
    substitutedBuffer.glyphs() = prepared.glyphs;
    parts.substitution.apply(substitutedBuffer, definitions);
    const std::vector<text::ShapingGlyph>& substituted = substitutedBuffer.glyphs();

    text::GlyphBuffer work;
    std::vector<text::ValueRecord> adjustments;
    std::vector<text::ShapedGlyph> out;
    const auto decoding = [&](std::u16string_view run) {
        std::size_t sum = 0;
        char32_t previous = 0;
        bool previousContinues = false;
        for (std::size_t position = 0; position < run.size();) {
            const base::CodePointRead read = base::codePointAt(run, position);
            const bool continues = position != 0 && text::continuesCluster(read.codePoint, previous, previousContinues);
            sum += continues ? 1 : 0;
            previous = read.codePoint;
            previousContinues = continues;
            position += read.length;
        }
        return sum;
    };
    const auto characterMap = [&](std::u16string_view) {
        std::size_t sum = 0;
        for (const char32_t codePoint : prepared.codePoints) {
            sum += parts.glyphCache.glyphFor(parts.map, codePoint);
        }
        return sum;
    };
    const auto classes = [&](std::u16string_view) {
        std::size_t sum = 0;
        for (const text::ShapingGlyph& glyph : prepared.glyphs) {
            const bool ignorable = unicode::isDefaultIgnorableCodePoint(glyph.codePoint);
            const text::GlyphProperties properties =
                parts.properties.propertiesOf(definitions, glyph.glyph, glyph.codePoint, ignorable);
            sum += static_cast<std::size_t>(properties.glyphClass);
        }
        return sum;
    };
    const auto substituting = [&](std::u16string_view) {
        work.glyphs().assign(prepared.glyphs.begin(), prepared.glyphs.end());
        parts.substitution.apply(work, definitions);
        return work.glyphs().size();
    };
    const auto advances = [&](std::u16string_view) {
        std::size_t sum = 0;
        for (const text::ShapingGlyph& glyph : substituted) {
            sum += static_cast<std::size_t>(parts.glyphData.metrics(glyph.glyph).advanceWidth);
        }
        return sum;
    };
    const auto kerningStage = [&](std::u16string_view) {
        adjustments.assign(substituted.size(), text::ValueRecord{});
        parts.kerning.apply(substituted, adjustments);
        return adjustments.size() + static_cast<std::size_t>(adjustments.front().xAdvance != 0);
    };
    const auto whole = [&](std::u16string_view run) {
        parts.shaper.shape(run, out);
        return out.size();
    };
    std::printf("%-18s %4zu %4zu", named.file.c_str(), parts.substitution.lookupCount(), parts.kerning.lookupCount());
    for (const double nanoseconds :
         {nanosecondsACharacter(text, checksum, decoding), nanosecondsACharacter(text, checksum, characterMap),
          nanosecondsACharacter(text, checksum, classes), nanosecondsACharacter(text, checksum, substituting),
          nanosecondsACharacter(text, checksum, advances), nanosecondsACharacter(text, checksum, kerningStage),
          nanosecondsACharacter(text, checksum, whole)}) {
        std::printf(" %8.1f", nanoseconds);
    }
    std::printf("\n");
}

void printStagesHeader() {
    std::printf("Each stage alone, english (gsub, gpos: lookups planned):\n");
    std::printf("%-18s %4s %4s %8s %8s %8s %8s %8s %8s %8s\n", "face", "gsub", "gpos", "decode", "cmap", "classes",
                "subst", "advances", "kerning", "whole");
}

} // namespace

int main() {
    const std::vector<NamedFont> fonts = benchmarkFonts();
    const std::vector<Text> texts = benchmarkTexts();
    std::printf("Nanoseconds a character, median of %d rounds.\n\n", rounds);
    std::size_t checksum = 0;
    printStagesHeader();
    for (const NamedFont& named : fonts) {
        const auto font = text::openFont(base::ByteView(named.bytes), named.faceIndex);
        if (font && isNamed(named.file) && text::GlyphData::read(*font) && text::readCharacterMap(*font)) {
            printStages(named, *font, texts.front().text, checksum);
        }
    }
    std::printf("\nWhole runs. k: kerning alone; k+s: with Latin's substitutions; s: substitution's own cost\n");
    std::printf("(k+s - k); s/hb: ours against HarfBuzz's. lookups: GSUB lookups planned.\n");
    std::vector<FaceResult> others;
    printHeader();
    for (const NamedFont& named : fonts) {
        const auto font = text::openFont(base::ByteView(named.bytes), named.faceIndex);
        if (!font) {
            continue;
        }
        std::optional<FaceShapers> shapers = shapersFor(*font);
        if (!shapers) {
            continue;
        }
        const bool shown = isNamed(named.file);
        for (const Text& text : texts) {
            const Times times = timesFor(named, *shapers, text.text, checksum);
            if (shown) {
                printRow(named.file, text.name, shapers->lookups, times);
            } else {
                others.push_back(
                    {.face = named.file, .textName = text.name, .lookups = shapers->lookups, .times = times});
            }
        }
        if (named.file == "segoeui.ttf") {
            printGrowth(named, *shapers, texts.front().text, checksum);
            std::printf("\n");
            printHeader();
        }
    }
    std::ranges::sort(others, [](const FaceResult& a, const FaceResult& b) {
        return a.times.oursSubstitution() - a.times.harfBuzzSubstitution() >
               b.times.oursSubstitution() - b.times.harfBuzzSubstitution();
    });
    std::printf("\nThe other %zu face-texts, most ns behind HarfBuzz's substitution first:\n", others.size());
    printHeader();
    for (std::size_t index = 0; index < std::min(slowestShown, others.size()); ++index) {
        printRow(others[index].face, others[index].textName, others[index].lookups, others[index].times);
    }
    std::printf("\n(checksum %zu)\n", checksum);
}
