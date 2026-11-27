# The Unicode tables, generated at build time from the UCD tools/fetch_ucd.py downloaded and the break machines
# tools/fetch_break_machines.py did (docs/architecture/unicode.md): each a header and a source in
# build/<preset>/generated/unicode, included as "unicode/line_break.h".
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(UCD ${CMAKE_SOURCE_DIR}/build/third_party/UCD)
set(MACHINES ${CMAKE_SOURCE_DIR}/build/third_party/break_machines)
set(GENERATED ${CMAKE_BINARY_DIR}/generated/unicode)
set(GENERATOR
    ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
    ${CMAKE_SOURCE_DIR}/tools/code_point_trie.py
)
# The files the break machines' symbols are evaluated over (tools/generate_break_machine.py).
set(PROPERTY_FILES
    ${UCD}/PropertyAliases.txt
    ${UCD}/PropertyValueAliases.txt
    ${UCD}/LineBreak.txt
    ${UCD}/EastAsianWidth.txt
    ${UCD}/extracted/DerivedGeneralCategory.txt
    ${UCD}/emoji/emoji-data.txt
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
add_custom_command(
    OUTPUT ${GENERATED}/default_ignorable_code_point.h ${GENERATED}/default_ignorable_code_point.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
        ${UCD}/DerivedCoreProperties.txt default_ignorable_code_point ${GENERATED}
        --binary Default_Ignorable_Code_Point
    DEPENDS ${GENERATOR} ${UCD}/DerivedCoreProperties.txt
)
add_custom_command(
    OUTPUT ${GENERATED}/canonical_combining_class.h ${GENERATED}/canonical_combining_class.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
        ${UCD}/extracted/DerivedCombiningClass.txt canonical_combining_class ${GENERATED}
        --numeric ${UCD}/PropertyValueAliases.txt ccc
    DEPENDS ${GENERATOR} ${UCD}/extracted/DerivedCombiningClass.txt ${UCD}/PropertyValueAliases.txt
)
add_custom_command(
    OUTPUT ${GENERATED}/line_break_machine.h ${GENERATED}/line_break_machine.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_break_machine.py
        ${UCD} ${MACHINES} LineBreak line_break_machine ${GENERATED}
    DEPENDS ${GENERATOR} ${CMAKE_SOURCE_DIR}/tools/generate_break_machine.py ${PROPERTY_FILES}
        ${MACHINES}/LineBreakSymbols/LineBreakSymbols.txt
        ${MACHINES}/LineBreakStates/LineBreakStates.txt
        ${MACHINES}/LineBreakTransitions/LineBreakTransitions.txt
)

add_library(unicode STATIC
    ${GENERATED}/line_break.cpp
    ${GENERATED}/east_asian_width.cpp
    ${GENERATED}/general_category.cpp
    ${GENERATED}/extended_pictographic.cpp
    ${GENERATED}/default_ignorable_code_point.cpp
    ${GENERATED}/canonical_combining_class.cpp
    ${GENERATED}/line_break_machine.cpp
    line_breaker.cpp
)
target_include_directories(unicode PUBLIC ${CMAKE_BINARY_DIR}/generated)
