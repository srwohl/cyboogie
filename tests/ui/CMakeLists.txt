target_sources(tango_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/test_property_inspector_state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/test_diff_panel_state.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/test_history_state.cpp
)

target_sources(tango_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src/ui/DevicePollingPanel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/DiffPanel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PropertyApply.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PropertyEditRow.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PropertyHistoryPanel.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/PropertyInspector.cpp
    ${CMAKE_SOURCE_DIR}/src/ui/Theme.cpp
)

target_link_libraries(tango_tests PRIVATE imgui)
