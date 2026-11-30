# The known local names, generated at build time from known_names.txt by tools/generate_dom_names.py
# (docs/architecture/dom.md): in build/<preset>/generated/dom, included as "dom/known_names.h".
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(GENERATED ${CMAKE_BINARY_DIR}/generated)

add_custom_command(
    OUTPUT
        ${GENERATED}/dom/known_names.h
        ${GENERATED}/dom/known_names.cpp
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/tools/generate_dom_names.py
        ${CMAKE_CURRENT_SOURCE_DIR}/known_names.txt ${GENERATED}
    DEPENDS
        ${CMAKE_SOURCE_DIR}/tools/generate_dom_names.py
        ${CMAKE_CURRENT_SOURCE_DIR}/known_names.txt
)

add_library(dom STATIC
    ${GENERATED}/dom/known_names.cpp
    local_name_table.cpp
    node.cpp
    document.cpp
    clone.cpp
    element.cpp
    element_steps.cpp
    option_element.cpp
    select_element.cpp
    selectedcontent_element.cpp
    microtask_queue.cpp
    tree_printer.cpp
)
target_include_directories(dom PUBLIC ${GENERATED})
target_link_libraries(dom PUBLIC
    base
)
