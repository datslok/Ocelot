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

# What fontTools reads in each test font, the answers the font tests compare against (tools/dump_font.py): beside
# the fonts, shared by every build folder, so tests read them by path from the repo as the UCD.
set(THIRD_PARTY ${CMAKE_SOURCE_DIR}/build/third_party)
set(FONT_DUMPER ${CMAKE_SOURCE_DIR}/tools/dump_font.py)
add_custom_command(
    OUTPUT ${THIRD_PARTY}/font_dumps/ahem.txt
    COMMAND ${Python3_EXECUTABLE} -I ${FONT_DUMPER} ${THIRD_PARTY}/fonttools
        ${THIRD_PARTY}/fonts/Ahem/Ahem.ttf ${THIRD_PARTY}/font_dumps/ahem.txt
    DEPENDS ${FONT_DUMPER} ${THIRD_PARTY}/fonts/Ahem/Ahem.ttf
)
add_custom_command(
    OUTPUT ${THIRD_PARTY}/font_dumps/dejavu_sans.txt
    COMMAND ${Python3_EXECUTABLE} -I ${FONT_DUMPER} ${THIRD_PARTY}/fonttools
        ${THIRD_PARTY}/fonts/DejaVu/dejavu-sans-ttf-2.37/ttf/DejaVuSans.ttf
        ${THIRD_PARTY}/font_dumps/dejavu_sans.txt
    DEPENDS ${FONT_DUMPER} ${THIRD_PARTY}/fonts/DejaVu/dejavu-sans-ttf-2.37/ttf/DejaVuSans.ttf
)

add_executable(tests
    test.cpp
    progress.cpp
    framework_test.cpp
    progress_test.cpp
    utf8_test.cpp
    utf8_decoder_test.cpp
    get_encoding_test.cpp
    bom_sniff_test.cpp
    single_byte_decoder_test.cpp
    utf16_decoder_test.cpp
    make_decoder_test.cpp
    html5lib_encoding_test.cpp
    meta_charset_test.cpp
    prescan_test.cpp
    encoding_sniffing_test.cpp
    utf16_test.cpp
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
    mapped_file_test.cpp
    system_fonts_test.cpp
    picture_test.cpp
    paragraph_view_test.cpp
    appearance_test.cpp
    screenshot_command_test.cpp
    launch_options_test.cpp
    browser_settings_test.cpp
    unicode_checks.cpp
    code_point_trie_test.cpp
    unicode_properties_test.cpp
    line_break_machine_test.cpp
    line_breaker_test.cpp
    byte_view_test.cpp
    direct_mapped_cache_test.cpp
    font_builder.cpp
    context_builder.cpp
    context_fonts.cpp
    font_dump.cpp
    font_directory_test.cpp
    font_header_tables_test.cpp
    line_metrics_test.cpp
    paragraph_test.cpp
    draw_text_test.cpp
    character_map_test.cpp
    glyph_paths.cpp
    glyph_outline_test.cpp
    glyph_data_test.cpp
    coverage_test.cpp
    glyph_digest_test.cpp
    glyph_buffer_test.cpp
    class_def_test.cpp
    glyph_definitions_test.cpp
    layout_table_test.cpp
    lookup_plan_test.cpp
    pair_lookup_test.cpp
    kern_table_test.cpp
    kerning_test.cpp
    harfbuzz_shaper.cpp
    harfbuzz_shaper_test.cpp
    grapheme_clusters_test.cpp
    shaper_comparison.cpp
    shaper_test.cpp
    mark_zeroing_test.cpp
    gsub_font.cpp
    substitution_test.cpp
    glyph_matcher_test.cpp
    context_match_test.cpp
    ligature_test.cpp
    context_subtable_test.cpp
    nested_lookup_test.cpp
    contextual_substitution_test.cpp
    context_digest_test.cpp
    work_budget_test.cpp
    modified_combining_class_test.cpp
    flatten_test.cpp
    rasterizer_test.cpp
    exact_coverage.cpp
    hash_test.cpp
    glyph_cache_test.cpp
    mask_gamma_test.cpp
    draw_glyph_test.cpp
    png_reader.cpp
    png_reader_test.cpp
    image_compare.cpp
    image_compare_test.cpp
    reference_picture.cpp
    reference_picture_test.cpp
    text_line.cpp
    text_line_test.cpp
    reference_text_test.cpp
    test_settings.cpp
    eye_text_test.cpp
    ${CMAKE_BINARY_DIR}/generated/tests/unicode_test_values.cpp
    ${THIRD_PARTY}/font_dumps/ahem.txt
    ${THIRD_PARTY}/font_dumps/dejavu_sans.txt
)
target_link_libraries(tests PRIVATE
    base
    encoding
    html
    unicode
    text
    compression
    image
    core
    platform
    app
    harfbuzz
)
target_include_directories(tests PRIVATE ${CMAKE_BINARY_DIR}/generated)
# The values past a plain list: where the repo is, so tests read their data files from wherever tests.exe starts
# (test::readSourceFile), and the build folder, where pictures failing their references are saved.
target_compile_definitions(tests PRIVATE
    OCELOT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    OCELOT_BINARY_DIR="${CMAKE_BINARY_DIR}"
)

# ninja reftest-save: the reference pictures saved anew into tests/references, after looking at them; the user's
# command only (a hook asks first).
add_custom_target(reftest-save
    COMMAND tests --save-references referenceText
    DEPENDS tests
    USES_TERMINAL
)
