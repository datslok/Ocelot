add_library(platform STATIC
    command_pipe.cpp
)
target_link_libraries(platform PUBLIC
    core
PRIVATE
    advapi32
)
