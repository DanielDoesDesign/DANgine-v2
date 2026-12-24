find_package(doctest CONFIG REQUIRED)

add_executable(dangine_tests
    test_main.cpp
    test_cvar_console.cpp
    test_render_util.cpp
    test_mcp.cpp
    test_control.cpp
    test_grid_map.cpp
    test_physics.cpp
    test_ui.cpp
    test_model.cpp
    test_registry.cpp
    test_bb_models.cpp
    test_perf_watch.cpp
    test_camera.cpp
    test_input.cpp
)
# Game-side pure logic (the sandbox library) is tested too when the sandbox is built.
if(TARGET sandbox_game)
    target_sources(dangine_tests PRIVATE test_entity_props.cpp)
    target_include_directories(dangine_tests PRIVATE ${PROJECT_SOURCE_DIR}/game/sandbox/src)
    target_link_libraries(dangine_tests PRIVATE sandbox_game)
endif()
target_compile_definitions(dangine_tests PRIVATE DANGINE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
# Tests may reach into engine internals (src/) for pure-logic units.
target_include_directories(dangine_tests PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
target_link_libraries(dangine_tests PRIVATE DANgine::engine doctest::doctest nlohmann_json::nlohmann_json SDL3::SDL3)

# Pure game-side geometry (no window): link the sandbox library for its sources.
if(TARGET sandbox_game)
    target_sources(dangine_tests PRIVATE test_cad_geometry.cpp)
    target_include_directories(dangine_tests PRIVATE ${PROJECT_SOURCE_DIR}/game/sandbox/src)
    target_link_libraries(dangine_tests PRIVATE sandbox_game)
endif()

include(${doctest_DIR}/doctest.cmake)
doctest_discover_tests(dangine_tests)

# Scenario tests: each tests/scenarios/*.json runs in the real sandbox (window + GPU),
# driving the player with injected input / autopilot and asserting on watched values.
# The same files can be run live over MCP with run_script {"file": ...}.
if(TARGET sandbox)
    file(GLOB scenario_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/scenarios/*.json)
    foreach(scenario IN LISTS scenario_files)
        get_filename_component(scenario_name ${scenario} NAME_WE)
        add_test(NAME scenario.${scenario_name}
                 COMMAND sandbox --no-mcp +r_vsync 0 --script ${scenario} --script-exit --hidden
                 WORKING_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
        set_tests_properties(scenario.${scenario_name} PROPERTIES LABELS "scenario" TIMEOUT 120)
    endforeach()
    # The full level 1-5 run plays ~23k updates (about two minutes alone).
    set_tests_properties(scenario.playthrough PROPERTIES TIMEOUT 400)
endif()
