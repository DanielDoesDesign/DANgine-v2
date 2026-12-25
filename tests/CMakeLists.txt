find_package(doctest CONFIG REQUIRED)

add_executable(dangine_tests
    test_main.cpp
    test_cvar_console.cpp
    test_render_util.cpp
    test_mcp.cpp
    test_control.cpp
    test_grid_map.cpp
    test_grid_mesh.cpp
    test_physics.cpp
    test_brushes.cpp
    test_ui.cpp
    test_model.cpp
    test_registry.cpp
    test_bb_models.cpp
    test_perf_watch.cpp
    test_camera.cpp
    test_portal_math.cpp
    test_input.cpp
    test_mesh_edges.cpp
    test_data_table.cpp
    test_speech_bubble.cpp
    test_anim.cpp
    test_sequence.cpp
    test_bbmodel.cpp
    test_areas.cpp
    test_area_lighting.cpp
    test_jobs.cpp
    test_heightfield_chunks.cpp
    test_collision_tiles.cpp
    test_frustum.cpp
)
# Game-side pure logic (the sandbox library) is tested too when the sandbox is built.
if(TARGET sandbox_game) # game-side pure logic: the editor's modules
    target_sources(dangine_tests PRIVATE test_entity_props.cpp test_cad_geometry.cpp test_level_files.cpp test_gizmo3d.cpp test_conversation.cpp test_sleep.cpp test_doors.cpp test_chunk_stream.cpp test_chunk_render.cpp test_chunk_scatter.cpp test_chunk_lighting.cpp test_chunk_entities.cpp test_area_stream.cpp test_area_entities.cpp test_area_cull.cpp test_area_view.cpp test_chunk_view.cpp)
    target_sources(dangine_tests PRIVATE test_terrain_shape.cpp) # overworld height shaping per chunk
    target_include_directories(dangine_tests PRIVATE ${PROJECT_SOURCE_DIR}/game/sandbox/src)
    target_link_libraries(dangine_tests PRIVATE sandbox_game)
    add_dependencies(dangine_tests sandbox_assets)
endif()
target_compile_definitions(dangine_tests PRIVATE DANGINE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
# Tests may reach into engine internals (src/) for pure-logic units.
target_include_directories(dangine_tests PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
target_link_libraries(dangine_tests PRIVATE DANgine::engine doctest::doctest nlohmann_json::nlohmann_json SDL3::SDL3)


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
