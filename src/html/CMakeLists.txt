add_library(html STATIC
    meta_charset.cpp
    prescan.cpp
    encoding_sniffing.cpp
    html_settings.cpp
)
target_link_libraries(html PUBLIC
    base
    core
    encoding
)
