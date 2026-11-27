#include "harfbuzz_shaper.h"

#include <hb-ot.h>
#include <hb.h>

#include <format>
#include <memory>
#include <stdexcept>

namespace test {
namespace {

template <typename Object, void (*destroy)(Object*)>
struct Destroyer {
    void operator()(Object* object) const {
        destroy(object);
    }
};

using Blob = std::unique_ptr<hb_blob_t, Destroyer<hb_blob_t, hb_blob_destroy>>;
using Face = std::unique_ptr<hb_face_t, Destroyer<hb_face_t, hb_face_destroy>>;
using Font = std::unique_ptr<hb_font_t, Destroyer<hb_font_t, hb_font_destroy>>;
using Buffer = std::unique_ptr<hb_buffer_t, Destroyer<hb_buffer_t, hb_buffer_destroy>>;

std::vector<hb_feature_t> parseFeatures(std::string_view list) {
    std::vector<hb_feature_t> features;
    while (!list.empty()) {
        const std::size_t comma = list.find(',');
        const std::string_view name = list.substr(0, comma);
        hb_feature_t feature;
        if (!hb_feature_from_string(name.data(), static_cast<int>(name.size()), &feature)) {
            throw std::invalid_argument(std::format("not a HarfBuzz feature: {}", name));
        }
        features.push_back(feature);
        list = comma == std::string_view::npos ? std::string_view() : list.substr(comma + 1);
    }
    return features;
}

} // namespace

std::vector<HarfBuzzGlyph> shapeWithHarfBuzz(std::span<const std::uint8_t> fontBytes, std::uint32_t faceIndex,
                                             std::u16string_view text, std::string_view features) {
    const Blob blob(hb_blob_create(reinterpret_cast<const char*>(fontBytes.data()),
                                   static_cast<unsigned>(fontBytes.size()), HB_MEMORY_MODE_READONLY, nullptr, nullptr));
    const Face face(hb_face_create(blob.get(), faceIndex));
    // A new font's scale is its face's units per em, so positions come in font units.
    const Font font(hb_font_create(face.get()));
    const Buffer buffer(hb_buffer_create());
    hb_buffer_add_utf16(buffer.get(), reinterpret_cast<const std::uint16_t*>(text.data()),
                        static_cast<int>(text.size()), 0, static_cast<int>(text.size()));
    // Set, not guessed: Kerning::read picks its lookups by script, and HarfBuzz must pick the same.
    hb_buffer_set_direction(buffer.get(), HB_DIRECTION_LTR);
    hb_buffer_set_script(buffer.get(), HB_SCRIPT_LATIN);
    hb_buffer_set_language(buffer.get(), hb_language_from_string("en", -1));
    const std::vector<hb_feature_t> parsed = parseFeatures(features);
    hb_shape(font.get(), buffer.get(), parsed.data(), static_cast<unsigned>(parsed.size()));

    unsigned count = 0;
    const hb_glyph_info_t* infos = hb_buffer_get_glyph_infos(buffer.get(), &count);
    const hb_glyph_position_t* positions = hb_buffer_get_glyph_positions(buffer.get(), &count);
    std::vector<HarfBuzzGlyph> glyphs;
    glyphs.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        glyphs.push_back({
            .glyph = static_cast<std::uint16_t>(infos[i].codepoint),
            .cluster = infos[i].cluster,
            .xAdvance = positions[i].x_advance,
            .xOffset = positions[i].x_offset,
            .yOffset = positions[i].y_offset,
        });
    }
    return glyphs;
}

std::vector<std::uint16_t> lookupsWithHarfBuzz(std::span<const std::uint8_t> fontBytes, std::uint32_t faceIndex,
                                               std::string_view tableTag, std::string_view features,
                                               std::string_view language) {
    const Blob blob(hb_blob_create(reinterpret_cast<const char*>(fontBytes.data()),
                                   static_cast<unsigned>(fontBytes.size()), HB_MEMORY_MODE_READONLY, nullptr, nullptr));
    const Face face(hb_face_create(blob.get(), faceIndex));
    hb_segment_properties_t properties = HB_SEGMENT_PROPERTIES_DEFAULT;
    properties.direction = HB_DIRECTION_LTR;
    properties.script = HB_SCRIPT_LATIN;
    properties.language = hb_language_from_string(language.data(), static_cast<int>(language.size()));
    const std::vector<hb_feature_t> parsed = parseFeatures(features);
    const std::unique_ptr<hb_shape_plan_t, Destroyer<hb_shape_plan_t, hb_shape_plan_destroy>> plan(
        hb_shape_plan_create(face.get(), &properties, parsed.data(), static_cast<unsigned>(parsed.size()), nullptr));
    const std::unique_ptr<hb_set_t, Destroyer<hb_set_t, hb_set_destroy>> set(hb_set_create());
    const hb_tag_t table = hb_tag_from_string(tableTag.data(), static_cast<int>(tableTag.size()));
    hb_ot_shape_plan_collect_lookups(plan.get(), table, set.get());
    std::vector<std::uint16_t> lookups;
    for (hb_codepoint_t lookup = HB_SET_VALUE_INVALID; hb_set_next(set.get(), &lookup);) {
        lookups.push_back(static_cast<std::uint16_t>(lookup));
    }
    return lookups;
}

std::string describe(const HarfBuzzGlyph& glyph) {
    return std::format("glyph {} cluster {} advance {} offset ({}, {})", glyph.glyph, glyph.cluster, glyph.xAdvance,
                       glyph.xOffset, glyph.yOffset);
}

} // namespace test
