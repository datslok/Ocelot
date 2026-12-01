add_library(paint STATIC
    display_list.cpp
    raster.cpp
)
target_link_libraries(paint PUBLIC
    base
    css
    layout
    text
)
