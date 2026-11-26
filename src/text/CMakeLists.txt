add_library(text STATIC
    font_error.cpp
    table_directory.cpp
    header_tables.cpp
    font.cpp
    character_map.cpp
    glyph_outline.cpp
    simple_glyph.cpp
    glyph_data.cpp
    coverage.cpp
    class_def.cpp
    glyph_definitions.cpp
    layout_table.cpp
    pair_lookup.cpp
    kern_table.cpp
    kerning.cpp
    shaper.cpp
    flatten.cpp
    rasterizer.cpp
    text_settings.cpp
    glyph_cache.cpp
    mask_gamma.cpp
    draw_glyph.cpp
)
target_link_libraries(text PUBLIC
    base
    core
)
