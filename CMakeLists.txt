cmake_minimum_required(VERSION 3.25)
project(boogie VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(CompilerWarnings)

# --------------------------------------------------------------------------
# Dependencies via conda-forge (CMAKE_PREFIX_PATH set from CONDA_PREFIX)
# --------------------------------------------------------------------------
find_package(PkgConfig REQUIRED)

# cppTango — use pkg-config (conda-forge cpptango ships tango.pc)
pkg_check_modules(Tango REQUIRED IMPORTED_TARGET tango)

find_package(glfw3 REQUIRED)
find_package(OpenGL REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(yaml-cpp REQUIRED)
find_package(spdlog REQUIRED)
find_package(Catch2 3 REQUIRED)

# tomlplusplus — header-only, find via cmake config or manual
find_package(tomlplusplus QUIET)
if(NOT tomlplusplus_FOUND)
    find_path(TOMLPLUSPLUS_INCLUDE_DIR toml++/toml.hpp
        PATHS "${CMAKE_PREFIX_PATH}/include"
    )
    if(TOMLPLUSPLUS_INCLUDE_DIR)
        add_library(tomlplusplus::tomlplusplus INTERFACE IMPORTED)
        target_include_directories(tomlplusplus::tomlplusplus INTERFACE "${TOMLPLUSPLUS_INCLUDE_DIR}")
    else()
        message(FATAL_ERROR "tomlplusplus not found")
    endif()
endif()

# --------------------------------------------------------------------------
# Dear ImGui (docking branch) via FetchContent
# --------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        docking
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui SYSTEM PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL ${CMAKE_DL_LIBS})
target_compile_options(imgui PRIVATE -w)  # suppress warnings in third-party

# --------------------------------------------------------------------------
# Core library (db + model + controller — no UI dependency)
# --------------------------------------------------------------------------
add_library(tango_core STATIC
    src/controller/AdminActions.cpp
    src/controller/AsyncDispatcher.cpp
    src/controller/BulkActionPlanner.cpp
    src/controller/JumpService.cpp
    src/controller/ProvisioningService.cpp
    src/db/DbCache.cpp
    src/db/ResFileIO.cpp
    src/db/TangoConnection.cpp
    src/db/TangoDbClient.cpp
    tests/mock/MockTangoDbClient.cpp
    src/model/DeviceClassList.cpp
    src/model/NodePresentation.cpp
    src/model/TabSpec.cpp
    src/model/NodeTraits.cpp
    src/model/TreeModel.cpp
    src/model/NavHistory.cpp
    src/model/PropertyLoader.cpp
    src/model/NodeCapabilities.cpp
    src/model/TreeEntity.cpp
    src/model/AppState.cpp
    src/model/TangoArgType.cpp
    src/model/TangoArgParser.cpp
    src/controller/DeviceSession.cpp
)
target_include_directories(tango_core PUBLIC src tests/mock)
target_link_libraries(tango_core PUBLIC
    PkgConfig::Tango
    spdlog::spdlog
    nlohmann_json::nlohmann_json
    yaml-cpp::yaml-cpp
    tomlplusplus::tomlplusplus
)
set_project_warnings(tango_core)

# --------------------------------------------------------------------------
# Main executable
# --------------------------------------------------------------------------
add_executable(boogie
    src/main.cpp
    src/ui/App.cpp
    src/ui/MainWindow.cpp
    src/ui/PropertyApply.cpp
    src/ui/PropertyEditRow.cpp
    src/ui/PropertyInspector.cpp
    src/ui/DiffPanel.cpp
    src/ui/TreePane.cpp
    src/ui/TreeView.cpp
    src/ui/StatusBar.cpp
    src/ui/BreadcrumbBar.cpp
    src/ui/Theme.cpp
    src/ui/DeviceSetupPanel.cpp
    src/ui/DevicePollingPanel.cpp
    src/ui/DeviceLoggingPanel.cpp
    src/ui/DevicePipePanel.cpp
    src/ui/AttributeConfigPanel.cpp
    src/ui/PropertyHistoryPanel.cpp
    src/ui/RuntimeSummaryPanel.cpp
    src/ui/DeviceTestPanel.cpp
)
target_link_libraries(boogie PRIVATE
    tango_core
    imgui
)
target_compile_definitions(boogie PRIVATE
    TANGO_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets"
)
set_project_warnings(boogie)

# --------------------------------------------------------------------------
# Tests
# --------------------------------------------------------------------------
enable_testing()
add_subdirectory(tests)
