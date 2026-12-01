add_library(platform STATIC
    command_pipe.cpp
    window.cpp
    input.cpp
    mapped_file.cpp
    system_fonts.cpp
    wheel_setting.cpp
)
target_link_libraries(platform PUBLIC
    core
PRIVATE
    base
    advapi32
    dwrite
    SDL3::SDL3-static
)
