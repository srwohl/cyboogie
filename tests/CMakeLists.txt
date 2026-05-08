add_executable(tango_tests
    test_nav_history.cpp
)
target_link_libraries(tango_tests PRIVATE
    tango_core
    Catch2::Catch2WithMain
)

include(CTest)
include(Catch)
catch_discover_tests(tango_tests)
