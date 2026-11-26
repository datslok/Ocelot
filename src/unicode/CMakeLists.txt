# The Unicode tables, generated at build time from the UCD tools/fetch_ucd.py downloaded (docs/architecture/unicode.md):
# each a header and a source in build/<preset>/generated/unicode, included as "unicode/line_break.h".
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(UCD ${CMAKE_SOURCE_DIR}/build/third_party/UCD)
set(GENERATED ${CMAKE_BINARY_DIR}/generated/unicode)
set(GENERATOR
    ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
    ${CMAKE_SOURCE_DIR}/tools/code_point_trie.py
)

add_custom_command(
    OUTPUT ${GENERATED}/line_break.h ${GENERATED}/line_break.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
        ${UCD}/LineBreak.txt line_break ${GENERATED}
    DEPENDS ${GENERATOR} ${UCD}/LineBreak.txt
)
add_custom_command(
    OUTPUT ${GENERATED}/east_asian_width.h ${GENERATED}/east_asian_width.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
        ${UCD}/EastAsianWidth.txt east_asian_width ${GENERATED}
    DEPENDS ${GENERATOR} ${UCD}/EastAsianWidth.txt
)
add_custom_command(
    OUTPUT ${GENERATED}/general_category.h ${GENERATED}/general_category.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
        ${UCD}/extracted/DerivedGeneralCategory.txt general_category ${GENERATED}
    DEPENDS ${GENERATOR} ${UCD}/extracted/DerivedGeneralCategory.txt
)
add_custom_command(
    OUTPUT ${GENERATED}/extended_pictographic.h ${GENERATED}/extended_pictographic.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
        ${UCD}/emoji/emoji-data.txt extended_pictographic ${GENERATED} --binary Extended_Pictographic
    DEPENDS ${GENERATOR} ${UCD}/emoji/emoji-data.txt
)

add_library(unicode STATIC
    ${GENERATED}/line_break.cpp
    ${GENERATED}/east_asian_width.cpp
    ${GENERATED}/general_category.cpp
    ${GENERATED}/extended_pictographic.cpp
)
target_include_directories(unicode PUBLIC ${CMAKE_BINARY_DIR}/generated)
