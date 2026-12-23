find_package(doctest CONFIG REQUIRED)

add_executable(dangine_tests
    test_main.cpp
    test_cvar_console.cpp
    test_render_util.cpp
    test_mcp.cpp
    test_control.cpp
    test_grid_map.cpp
    test_physics.cpp
)
# Tests may reach into engine internals (src/) for pure-logic units.
target_include_directories(dangine_tests PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
target_link_libraries(dangine_tests PRIVATE DANgine::engine doctest::doctest nlohmann_json::nlohmann_json SDL3::SDL3)

include(${doctest_DIR}/doctest.cmake)
doctest_discover_tests(dangine_tests)
