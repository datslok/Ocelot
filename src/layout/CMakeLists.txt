add_library(layout STATIC
    box_tree.cpp
    box_tree_printer.cpp
    layout_unit.cpp
    block_layout.cpp
    block_stack.cpp
    scrolling_area.cpp
    font_cache.cpp
    inline_content.cpp
    inline_layout.cpp
)
target_link_libraries(layout PUBLIC
    base
    dom
    css
    text
    unicode
)
