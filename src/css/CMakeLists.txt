add_library(css STATIC
    style_settings.cpp
    default_style.cpp
    style_resolver.cpp
    color_scheme.cpp
    preprocess.cpp
    tokenizer.cpp
    token_stream.cpp
)
target_link_libraries(css PUBLIC
    base
    core
    dom
)
