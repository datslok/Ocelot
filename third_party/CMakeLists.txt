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
add_subdirectory(${CMAKE_SOURCE_DIR}/build/third_party/SDL ${CMAKE_BINARY_DIR}/SDL EXCLUDE_FROM_ALL SYSTEM)
