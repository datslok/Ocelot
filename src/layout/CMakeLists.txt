add_library(layout STATIC
    box_tree.cpp
    box_tree_printer.cpp
)
target_link_libraries(layout PUBLIC
    base
    dom
    css
)
