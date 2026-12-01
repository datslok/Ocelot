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

# html5lib's tokenizer tests as plain lines tests/html5lib_tokenizer_test.cpp reads (tools/convert_tokenizer_tests.py),
# beside the tests they come from.
set(TOKENIZER_TESTS ${THIRD_PARTY}/html5lib-tests/tokenizer)
set(TOKENIZER_CONVERTER ${CMAKE_SOURCE_DIR}/tools/convert_tokenizer_tests.py)
add_custom_command(
    OUTPUT ${THIRD_PARTY}/html5lib_tokenizer/tests.txt
    COMMAND ${Python3_EXECUTABLE} -I ${TOKENIZER_CONVERTER} ${TOKENIZER_TESTS}
        ${THIRD_PARTY}/html5lib_tokenizer/tests.txt
    DEPENDS
        ${TOKENIZER_CONVERTER}
        ${TOKENIZER_TESTS}/contentModelFlags.test
        ${TOKENIZER_TESTS}/domjs.test
        ${TOKENIZER_TESTS}/entities.test
        ${TOKENIZER_TESTS}/escapeFlag.test
        ${TOKENIZER_TESTS}/namedEntities.test
        ${TOKENIZER_TESTS}/numericEntities.test
        ${TOKENIZER_TESTS}/pendingSpecChanges.test
        ${TOKENIZER_TESTS}/test1.test
        ${TOKENIZER_TESTS}/test2.test
        ${TOKENIZER_TESTS}/test3.test
        ${TOKENIZER_TESTS}/test4.test
        ${TOKENIZER_TESTS}/unicodeChars.test
        ${TOKENIZER_TESTS}/unicodeCharsProblematic.test
)

# css-parsing-tests as plain lines tests/css_parsing_tests_test.cpp reads (tools/convert_css_parsing_tests.py).
set(CSS_PARSING_TESTS ${THIRD_PARTY}/css-parsing-tests)
set(CSS_PARSING_CONVERTER ${CMAKE_SOURCE_DIR}/tools/convert_css_parsing_tests.py)
add_custom_command(
    OUTPUT ${THIRD_PARTY}/css_parsing_tests/tests.txt
    COMMAND ${Python3_EXECUTABLE} -I ${CSS_PARSING_CONVERTER} ${CSS_PARSING_TESTS}
        ${THIRD_PARTY}/css_parsing_tests/tests.txt
    DEPENDS
        ${CSS_PARSING_CONVERTER}
        ${CMAKE_SOURCE_DIR}/tools/convert_tokenizer_tests.py
        ${CSS_PARSING_TESTS}/component_value_list.json
)

# What every test program shares: TEST and the checks, main and the progress bar, reference pictures and --set's
# settings, and the two values past a plain list: where the repo is, so tests read their data files from wherever the
# program starts (test::readSourceFile), and the build folder, where pictures failing their references are saved.
add_library(test_framework STATIC
    test.cpp
    quoted.cpp
    progress.cpp
    test_settings.cpp
    png_reader.cpp
    image_compare.cpp
    fuzzy.cpp
    reference_picture.cpp
)
target_link_libraries(test_framework PUBLIC
    base
    core
    image
    compression
)
target_compile_definitions(test_framework PUBLIC
    OCELOT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    OCELOT_BINARY_DIR="${CMAKE_BINARY_DIR}"
)

# A layer's tests, compiled once for tests.exe and for the layer's own program, which links in seconds for plant
# loops (docs/architecture/testing.md).
add_library(dom_test_files OBJECT
    local_name_table_test.cpp
    dom_tree_test.cpp
    dom_clone_test.cpp
    template_contents_test.cpp
    select_option_test.cpp
    selectedcontent_test.cpp
    tree_printer_test.cpp
    node_pool_test.cpp
)
target_link_libraries(dom_test_files PUBLIC
    test_framework
    dom
)
add_executable(dom_tests)
target_link_libraries(dom_tests PRIVATE
    dom_test_files
)

add_library(html_test_files OBJECT
    html5lib_encoding_test.cpp
    meta_charset_test.cpp
    prescan_test.cpp
    head_scan_test.cpp
    tree_builder_meta_test.cpp
    encoding_sniffing_test.cpp
    parse_document_bytes_test.cpp
    view_source_test.cpp
    token_lines.cpp
    input_stream_test.cpp
    named_character_reference_matcher_test.cpp
    tokenizer_test.cpp
    html5lib_tokenizer_test.cpp
    tree_tests.cpp
    tree_tests_test.cpp
    active_formatting_elements_test.cpp
    tree_builder_test.cpp
    fragment_parsing_test.cpp
    tree_builder_depth_test.cpp
    doctype_quirks_test.cpp
    foreign_names_test.cpp
    wpt_tree_test.cpp
    ${THIRD_PARTY}/html5lib_tokenizer/tests.txt
)
target_link_libraries(html_test_files PUBLIC
    test_framework
    html
)
add_executable(html_tests)
target_link_libraries(html_tests PRIVATE
    html_test_files
)

add_library(css_test_files OBJECT
    style_resolver_test.cpp
    system_colors_test.cpp
    color_scheme_test.cpp
    css_tokenizer_test.cpp
    css_token_stream_test.cpp
    css_token_lines.cpp
    css_parsing_tests_test.cpp
    ${THIRD_PARTY}/css_parsing_tests/tests.txt
)
target_link_libraries(css_test_files PUBLIC
    test_framework
    css
)
add_executable(css_tests)
target_link_libraries(css_tests PRIVATE
    css_test_files
)

# Pages laid out in Ahem, shared by the layout and paint tests.
add_library(layout_test_support STATIC
    ahem_font_files.cpp
    laid_out_page.cpp
    layout_dump.cpp
)
target_link_libraries(layout_test_support PUBLIC
    test_framework
    layout
    html
)

add_library(layout_test_files OBJECT
    box_tree_test.cpp
    block_layout_test.cpp
    font_cache_test.cpp
    inline_content_test.cpp
    inline_layout_test.cpp
    text_run_test.cpp
    tab_stop_test.cpp
    scrolling_area_test.cpp
)
target_link_libraries(layout_test_files PUBLIC
    layout_test_support
)
add_executable(layout_tests)
target_link_libraries(layout_tests PRIVATE
    layout_test_files
)

add_library(paint_test_files OBJECT
    display_list_test.cpp
    raster_test.cpp
)
target_link_libraries(paint_test_files PUBLIC
    layout_test_support
    paint
)
add_executable(paint_tests)
target_link_libraries(paint_tests PRIVATE
    paint_test_files
)

add_executable(tests
    framework_test.cpp
    progress_test.cpp
    utf8_test.cpp
    utf8_decoder_test.cpp
    get_encoding_test.cpp
    bom_sniff_test.cpp
    single_byte_decoder_test.cpp
    utf16_decoder_test.cpp
    make_decoder_test.cpp
    utf16_test.cpp
    integer_parsing_test.cpp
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
    page_view_test.cpp
    appearance_test.cpp
    screenshot_command_test.cpp
    shortcuts_test.cpp
    scroll_commands_test.cpp
    wheel_scroll_test.cpp
    view_source_command_test.cpp
    launch_options_test.cpp
    headless_test.cpp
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
    loaded_face_test.cpp
    system_font_files_test.cpp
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
    png_reader_test.cpp
    image_compare_test.cpp
    fuzzy_test.cpp
    reftest.cpp
    reftest_test.cpp
    pages_test.cpp
    reference_picture_test.cpp
    text_line.cpp
    text_line_test.cpp
    reference_text_test.cpp
    eye_text_test.cpp
    ${CMAKE_BINARY_DIR}/generated/tests/unicode_test_values.cpp
    ${THIRD_PARTY}/font_dumps/ahem.txt
    ${THIRD_PARTY}/font_dumps/dejavu_sans.txt
)
target_link_libraries(tests PRIVATE
    test_framework
    dom_test_files
    html_test_files
    css_test_files
    layout_test_files
    paint_test_files
    base
    encoding
    dom
    html
    css
    layout
    paint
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

# ninja reftest-save: the reference pictures saved anew into tests/references, after looking at them; the user's
# command only (a hook asks first).
add_custom_target(reftest-save
    COMMAND tests --save-references referenceText
    DEPENDS tests
    USES_TERMINAL
)
