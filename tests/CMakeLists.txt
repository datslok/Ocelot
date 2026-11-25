add_executable(tests
    test.cpp
    framework_test.cpp
    utf8_test.cpp
)
target_link_libraries(tests PRIVATE
    base
)
