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

# The isolation proof: an app with the engine and its editor only (engine_only/CMakeLists.txt).
add_subdirectory(engine_only)

# Blender level pipeline (docs/design/BLENDER.md): only when tools/Blender/blender.cmd points at an
# installed Blender. Headless runs of the extension's QC and export code; outputs go to the build folder.
set(blender_tools ${PROJECT_SOURCE_DIR}/tools/Blender)
file(STRINGS ${blender_tools}/blender.cmd blender_exe_line REGEX "^set \"BLENDER_EXE=")
string(REGEX REPLACE "^set \"BLENDER_EXE=(.*)\"$" "\\1" BLENDER_EXE "${blender_exe_line}")
if(BLENDER_EXE AND EXISTS "${BLENDER_EXE}")
    set(bl_out ${CMAKE_CURRENT_BINARY_DIR}/blender)
    set(bl_py "${BLENDER_EXE}" -b --factory-startup --python-exit-code 1 --python)
    add_test(NAME blender.fixture
             COMMAND ${bl_py} ${blender_tools}/make_fixture.py -- --out ${bl_out}/cave_fixture.glb --save-blend ${bl_out}/cave_fixture.blend)
    set_tests_properties(blender.fixture PROPERTIES FIXTURES_SETUP blender_fixture)
    add_test(NAME blender.fixture_glb COMMAND ${bl_py} ${blender_tools}/tests/check_glb.py -- ${bl_out}/cave_fixture.glb)
    add_test(NAME blender.export_level
             COMMAND "${BLENDER_EXE}" -b ${bl_out}/cave_fixture.blend --python-exit-code 1
                     --python ${blender_tools}/export_level.py -- --out ${bl_out}/level/cave_fixture.glb)
    add_test(NAME blender.check_only
             COMMAND "${BLENDER_EXE}" -b ${bl_out}/cave_fixture.blend --python-exit-code 1
                     --python ${blender_tools}/export_level.py -- --check-only)
    set_tests_properties(blender.fixture_glb blender.export_level blender.check_only PROPERTIES FIXTURES_REQUIRED blender_fixture)
    add_test(NAME blender.checked_in_glb COMMAND ${bl_py} ${blender_tools}/tests/check_glb.py -- ${CMAKE_CURRENT_SOURCE_DIR}/data/cave_fixture.glb)
    add_test(NAME blender.qc_rules COMMAND ${bl_py} ${blender_tools}/tests/test_qc_rules.py -- ${bl_out}/rules)
    foreach(fault_expect IN ITEMS "unapplied_scale|unapplied scale" "dup_name|duplicate area id 'hall'"
                                  "bent_portal|portal is not planar" "orphan|stray_rock: is in no AREA_ collection")
        string(REPLACE "|" ";" fault_expect "${fault_expect}")
        list(GET fault_expect 0 fault)
        list(GET fault_expect 1 expect)
        add_test(NAME blender.fault.${fault}
                 COMMAND ${CMAKE_COMMAND} -DBLENDER=${BLENDER_EXE} -DSCRIPT=${blender_tools}/make_fixture.py
                         -DFAULT=${fault} -DOUT=${bl_out}/fault_${fault}.glb "-DEXPECT=${expect}"
                         -P ${blender_tools}/tests/expect_fail.cmake)
        set_tests_properties(blender.fault.${fault} PROPERTIES LABELS "blender" TIMEOUT 120)
    endforeach()
    set_tests_properties(blender.fixture blender.fixture_glb blender.export_level blender.check_only
                         blender.checked_in_glb blender.qc_rules PROPERTIES LABELS "blender" TIMEOUT 120)
else()
    message(STATUS "Blender not found (tools/Blender/blender.cmd): blender.* tests skipped")
endif()
