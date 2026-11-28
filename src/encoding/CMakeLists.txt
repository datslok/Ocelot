# The Encoding spec's encodings, labels and single-byte indexes, generated at build time from the encodings.json and
# indexes.json tools/fetch_encoding.py downloaded (docs/architecture/encoding.md): in build/<preset>/generated/encoding,
# included as "encoding/encodings.h" and "encoding/single_byte_indexes.h".
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(SPEC_DATA ${CMAKE_SOURCE_DIR}/build/third_party/encoding)
set(GENERATED ${CMAKE_BINARY_DIR}/generated)

add_custom_command(
    OUTPUT
        ${GENERATED}/encoding/encodings.h
        ${GENERATED}/encoding/encodings.cpp
        ${GENERATED}/encoding/single_byte_indexes.h
        ${GENERATED}/encoding/single_byte_indexes.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_encoding.py
        ${SPEC_DATA}/encodings/encodings.json ${SPEC_DATA}/indexes/indexes.json ${GENERATED}
    DEPENDS
        ${CMAKE_SOURCE_DIR}/tools/generate_encoding.py
        ${SPEC_DATA}/encodings/encodings.json
        ${SPEC_DATA}/indexes/indexes.json
)

add_library(encoding STATIC
    ${GENERATED}/encoding/encodings.cpp
    ${GENERATED}/encoding/single_byte_indexes.cpp
    get_encoding.cpp
    bom_sniff.cpp
    utf8_decoder.cpp
    single_byte_decoder.cpp
    utf16_decoder.cpp
    x_user_defined_decoder.cpp
    replacement_decoder.cpp
    make_decoder.cpp
)
target_include_directories(encoding PUBLIC ${GENERATED})
target_link_libraries(encoding PUBLIC
    base
)
