add_library(text STATIC
    font_error.cpp
    table_directory.cpp
    header_tables.cpp
    font.cpp
    character_map.cpp
)
target_link_libraries(text PUBLIC
    base
)
