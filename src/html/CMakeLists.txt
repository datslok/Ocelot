add_library(html STATIC
    meta_charset.cpp
    prescan.cpp
    encoding_sniffing.cpp
    html_settings.cpp
    parse_error.cpp
    input_stream.cpp
    tokenizer.cpp
)
target_link_libraries(html PUBLIC
    base
    core
    encoding
)
