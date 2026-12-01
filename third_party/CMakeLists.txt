# Others' code, built from pinned releases (docs/architecture/build.md). The source is fetched once into
# build/third_party, shared by every build folder; its options are in CMakePresets.json.
find_package(Python3 REQUIRED COMPONENTS Interpreter)

execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_sdl.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
# The Unicode Character Database: data files the Unicode tables are generated from, no code to build.
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_ucd.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
# fontTools and the fonts the font tests read: tools/dump_font.py turns each font into the tests' answers.
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_fonttools.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_fonts.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
# Unicode's state machines for breaking text: data the line breaker's tables are generated from.
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_break_machines.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
# The Encoding spec's labels and indexes: data the decoders' tables are generated from (docs/research/ENCODING.md).
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_encoding.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
# The HTML spec's named character references: data the tokenizer's table is generated from
# (docs/research/HTML_TOKENIZER.md).
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_entities.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
# html5lib-tests: the HTML parser's shared tests, data the C++ tests read (docs/research/ENCODING.md).
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_html5lib_tests.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
# web-platform-tests' tree construction tests, data the tree builder's tests read (docs/research/TREE_BUILDER.md).
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_wpt_tree_tests.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
# css-parsing-tests: the CSS parser's shared tests, data the C++ tests read (docs/research/CSS_SYNTAX.md).
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_css_parsing_tests.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
# HarfBuzz, the shaping tests' oracle (docs/research/SHAPING.md): its one-file source, linked by the tests only.
execute_process(
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/fetch_harfbuzz.py ${CMAKE_SOURCE_DIR}/build/third_party
    COMMAND_ERROR_IS_FATAL ANY
)
add_subdirectory(${CMAKE_SOURCE_DIR}/build/third_party/SDL ${CMAKE_BINARY_DIR}/SDL EXCLUDE_FROM_ALL SYSTEM)
add_library(harfbuzz STATIC EXCLUDE_FROM_ALL
    ${CMAKE_SOURCE_DIR}/build/third_party/harfbuzz/src/harfbuzz.cc
)
target_include_directories(harfbuzz SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/build/third_party/harfbuzz/src)
