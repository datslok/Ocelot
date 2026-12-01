add_library(app STATIC
    launch_options.cpp
    write_file.cpp
    headless.cpp
    headless_settings.cpp
    system_font_files.cpp
    browser_settings.cpp
    picture.cpp
    paragraph_view.cpp
    appearance.cpp
    screenshot_command.cpp
)
target_link_libraries(app PUBLIC
    core
    platform
    text
    html
    css
PRIVATE
    layout
    image
)

add_executable(ocelot
    main.cpp
)
target_link_libraries(ocelot PRIVATE
    app
)

# ninja run: builds and starts the browser from the repo root, where settings.cfg lives.
add_custom_target(run
    COMMAND ocelot
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    USES_TERMINAL
)
