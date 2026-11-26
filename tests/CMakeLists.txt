find_package(Python3 REQUIRED COMPONENTS Interpreter)

# The trie tests/code_point_trie_test.cpp checks, made from a ranges file by the Unicode generator
# (docs/architecture/unicode.md).
add_custom_command(
    OUTPUT
        ${CMAKE_BINARY_DIR}/generated/tests/unicode_test_values.h
        ${CMAKE_BINARY_DIR}/generated/tests/unicode_test_values.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
        ${CMAKE_CURRENT_SOURCE_DIR}/data/unicode_test_values.txt unicode_test_values
        ${CMAKE_BINARY_DIR}/generated/tests
    DEPENDS
        ${CMAKE_SOURCE_DIR}/tools/generate_unicode.py
        ${CMAKE_SOURCE_DIR}/tools/code_point_trie.py
        ${CMAKE_CURRENT_SOURCE_DIR}/data/unicode_test_values.txt
)

# What fontTools reads in each test font, the answers the font tests compare against (tools/dump_font.py).
set(THIRD_PARTY ${CMAKE_SOURCE_DIR}/build/third_party)
set(FONT_DUMPER ${CMAKE_SOURCE_DIR}/tools/dump_font.py)
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/generated/fonts/ahem.txt
    COMMAND ${Python3_EXECUTABLE} -I ${FONT_DUMPER} ${THIRD_PARTY}/fonttools
        ${THIRD_PARTY}/fonts/Ahem/Ahem.ttf ${CMAKE_BINARY_DIR}/generated/fonts/ahem.txt
    DEPENDS ${FONT_DUMPER} ${THIRD_PARTY}/fonts/Ahem/Ahem.ttf
)
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/generated/fonts/dejavu_sans.txt
    COMMAND ${Python3_EXECUTABLE} -I ${FONT_DUMPER} ${THIRD_PARTY}/fonttools
        ${THIRD_PARTY}/fonts/DejaVu/dejavu-sans-ttf-2.37/ttf/DejaVuSans.ttf
        ${CMAKE_BINARY_DIR}/generated/fonts/dejavu_sans.txt
    DEPENDS ${FONT_DUMPER} ${THIRD_PARTY}/fonts/DejaVu/dejavu-sans-ttf-2.37/ttf/DejaVuSans.ttf
)

add_executable(tests
    test.cpp
    progress.cpp
    framework_test.cpp
    progress_test.cpp
    utf8_test.cpp
    rect_test.cpp
    damage_test.cpp
    pixel_buffer_test.cpp
    checksum_test.cpp
    png_writer_test.cpp
    settings_visitor_test.cpp
    clock_test.cpp
    clock_commands_test.cpp
    settings_file_test.cpp
    command_registry_test.cpp
    settings_commands_test.cpp
    command_pipe_test.cpp
    window_test.cpp
    input_test.cpp
    picture_test.cpp
    appearance_test.cpp
    screenshot_command_test.cpp
    launch_options_test.cpp
    browser_settings_test.cpp
    unicode_checks.cpp
    code_point_trie_test.cpp
    unicode_properties_test.cpp
    ${CMAKE_BINARY_DIR}/generated/tests/unicode_test_values.cpp
    ${CMAKE_BINARY_DIR}/generated/fonts/ahem.txt
    ${CMAKE_BINARY_DIR}/generated/fonts/dejavu_sans.txt
)
target_link_libraries(tests PRIVATE
    base
    unicode
    compression
    image
    core
    platform
    app
)
target_include_directories(tests PRIVATE ${CMAKE_BINARY_DIR}/generated)
# The one value past a plain list: where the repo is, so tests read their data files from wherever tests.exe starts
# (test::readSourceFile).
target_compile_definitions(tests PRIVATE OCELOT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
