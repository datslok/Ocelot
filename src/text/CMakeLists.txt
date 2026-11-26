add_library(text STATIC
    font_error.cpp
    table_directory.cpp
    header_tables.cpp
    font.cpp
    character_map.cpp
    glyph_outline.cpp
    simple_glyph.cpp
    glyph_data.cpp
)
target_link_libraries(text PUBLIC
    base
)
