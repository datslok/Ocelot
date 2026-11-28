# The Encoding spec's encodings and labels, generated at build time from the encodings.json tools/fetch_encoding.py
# downloaded (docs/architecture/encoding.md): encodings.h and encodings.cpp in build/<preset>/generated/encoding,
# included as "encoding/encodings.h".
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(SPEC_DATA ${CMAKE_SOURCE_DIR}/build/third_party/encoding)
set(GENERATED ${CMAKE_BINARY_DIR}/generated)

add_custom_command(
    OUTPUT ${GENERATED}/encoding/encodings.h ${GENERATED}/encoding/encodings.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_encoding.py
        ${SPEC_DATA}/encodings/encodings.json ${GENERATED}
    DEPENDS ${CMAKE_SOURCE_DIR}/tools/generate_encoding.py ${SPEC_DATA}/encodings/encodings.json
)

add_library(encoding STATIC
    ${GENERATED}/encoding/encodings.cpp
    get_encoding.cpp
    bom_sniff.cpp
    utf8_decoder.cpp
)
target_include_directories(encoding PUBLIC ${GENERATED})
target_link_libraries(encoding PUBLIC
    base
)
