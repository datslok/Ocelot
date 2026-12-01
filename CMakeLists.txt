cmake_minimum_required(VERSION 3.28)

project(Ocelot LANGUAGES C CXX)

# Plain C++23, no GNU extensions, so the code stays portable (CLAUDE.md rule 8).
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# No C++20 modules: without this, CMake scans every file for them, a step per file for nothing.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# Others' code first, so our warnings and include folders below do not reach it.
add_subdirectory(third_party)

add_compile_options(-Wall -Wextra)

# __FILE__ relative to the repo (tests/x.cpp, not E:/Code/Browser/tests/x.cpp): short, clickable failure messages.
add_compile_options(-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/=)

# Includes are written from the src root: #include "base/utf8.h".
include_directories(src)

# Programs land at the top of the build folder: build/debug/ocelot.exe.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

add_subdirectory(src/base)
add_subdirectory(src/encoding)
add_subdirectory(src/core)
add_subdirectory(src/unicode)
add_subdirectory(src/text)
add_subdirectory(src/compression)
add_subdirectory(src/image)
add_subdirectory(src/dom)
add_subdirectory(src/html)
add_subdirectory(src/css)
add_subdirectory(src/layout)
add_subdirectory(src/paint)
add_subdirectory(src/platform)
add_subdirectory(src/app)
add_subdirectory(tests)
add_subdirectory(benchmarks)
