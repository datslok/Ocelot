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
