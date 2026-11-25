add_library(image STATIC
    png_writer.cpp
)
target_link_libraries(image PUBLIC
    base
PRIVATE
    compression
)
