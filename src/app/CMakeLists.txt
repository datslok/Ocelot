add_library(app STATIC
    launch_options.cpp
    browser_settings.cpp
)
target_link_libraries(app PUBLIC
    core
    platform
)

add_executable(ocelot
    main.cpp
)
target_link_libraries(ocelot PRIVATE
    app
)
