add_executable(tango_tests
    test_nav_history.cpp
    test_db_cache.cpp
    test_selection_set.cpp
    test_provisioning_preflight.cpp
    test_device_class_list.cpp
    test_mock_tango_db_client.cpp
    test_property_loader.cpp
    test_node_traits.cpp
    test_task_node_spec.cpp
    test_tree_model_paths.cpp
)
target_link_libraries(tango_tests PRIVATE
    tango_core
    Catch2::Catch2WithMain
)

add_subdirectory(ui)

include(CTest)
include(Catch)
catch_discover_tests(tango_tests)
