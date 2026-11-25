add_library(platform STATIC
    command_pipe.cpp
    window.cpp
    input.cpp
)
target_link_libraries(platform PUBLIC
    core
PRIVATE
    base
    advapi32
    SDL3::SDL3-static
)
