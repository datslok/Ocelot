add_executable(glyph_benchmark
    glyph_benchmark.cpp
)
target_link_libraries(glyph_benchmark PRIVATE
    text
    platform
    base
)
# Where the repo is, to find the fonts the build fetched, as tests do.
target_compile_definitions(glyph_benchmark PRIVATE
    OCELOT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

# ninja bench-glyphs: microseconds a glyph for each stage of drawing text.
add_custom_target(bench-glyphs
    COMMAND glyph_benchmark
    DEPENDS glyph_benchmark
    USES_TERMINAL
)

add_executable(line_break_benchmark
    line_break_benchmark.cpp
)
target_link_libraries(line_break_benchmark PRIVATE
    unicode
)

# ninja bench-line-breaks: nanoseconds a code unit for line breaking, one symbol lookup against four, and growth.
add_custom_target(bench-line-breaks
    COMMAND line_break_benchmark
    DEPENDS line_break_benchmark
    USES_TERMINAL
)

add_executable(shaping_benchmark
    shaping_benchmark.cpp
)
target_link_libraries(shaping_benchmark PRIVATE
    text
    platform
    base
    harfbuzz
)
# The repo's root, for the fonts the build fetched and the oracle's feature lists (tests/harfbuzz_shaper.h).
target_include_directories(shaping_benchmark PRIVATE
    ${CMAKE_SOURCE_DIR}
)
target_compile_definitions(shaping_benchmark PRIVATE
    OCELOT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

# ninja bench-shaping: nanoseconds a character to shape Latin text, ours and HarfBuzz's, kerning alone and with
# substitutions.
add_custom_target(bench-shaping
    COMMAND shaping_benchmark
    DEPENDS shaping_benchmark
    USES_TERMINAL
)
