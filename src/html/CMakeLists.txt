# The spec's named character references, generated at build time from the entities.json tools/fetch_entities.py
# downloaded (docs/architecture/html.md): in build/<preset>/generated/html, included as
# "html/named_character_references.h".
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(ENTITIES ${CMAKE_SOURCE_DIR}/build/third_party/entities/entities.json)
set(GENERATED ${CMAKE_BINARY_DIR}/generated)

add_custom_command(
    OUTPUT
        ${GENERATED}/html/named_character_references.h
        ${GENERATED}/html/named_character_references.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_entities.py ${ENTITIES} ${GENERATED}
    DEPENDS
        ${CMAKE_SOURCE_DIR}/tools/generate_entities.py
        ${ENTITIES}
)

add_library(html STATIC
    ${GENERATED}/html/named_character_references.cpp
    meta_charset.cpp
    prescan.cpp
    head_scan.cpp
    encoding_sniffing.cpp
    html_settings.cpp
    parse_error.cpp
    input_stream.cpp
    named_character_reference_matcher.cpp
    tokenizer.cpp
    element_categories.cpp
    open_elements.cpp
    active_formatting_elements.cpp
    doctype_quirks.cpp
    foreign_names.cpp
    tree_builder.cpp
    tree_builder_insertion.cpp
    tree_builder_head_modes.cpp
    tree_builder_body_modes.cpp
    tree_builder_adoption_agency.cpp
    tree_builder_table_modes.cpp
    tree_builder_frameset_modes.cpp
    tree_builder_template_mode.cpp
    tree_builder_foreign_content.cpp
    tree_builder_fragment.cpp
    view_source.cpp
)
target_include_directories(html PUBLIC ${GENERATED})
target_link_libraries(html PUBLIC
    base
    core
    encoding
    dom
)
