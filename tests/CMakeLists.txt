add_executable(tests
    test.cpp
    progress.cpp
    framework_test.cpp
    progress_test.cpp
    utf8_test.cpp
    settings_visitor_test.cpp
    settings_file_test.cpp
    command_registry_test.cpp
    settings_commands_test.cpp
)
target_link_libraries(tests PRIVATE
    base
    core
)
