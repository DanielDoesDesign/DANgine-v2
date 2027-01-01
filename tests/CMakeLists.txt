find_package(doctest CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)

# Unit tests, in executables by what they test (labels for ctest -L):
#   engine_tests      the engine and its editor: links only dangine + dangine_editor   (label engine)
#   game_tests        the sandbox game's logic and content                              (label game)
#   regression_tests  guardrails and contracts, run now and then on a release build, before a release
#                     or by an agent (label regression: ctest --preset regression); no debug preset runs it
# ctest gets one entry per test file (engine.<file> / game.<file>, a system each); a failure names
# the failing case. Run one file's cases directly: engine_tests -sf=*test_physics.cpp
set(engine_test_files
    test_math.cpp test_cvar_console.cpp test_render_util.cpp test_mcp.cpp test_control.cpp test_input.cpp test_ui.cpp
    test_perf_watch.cpp test_jobs.cpp test_registry.cpp test_camera.cpp test_cameras.cpp test_frustum.cpp test_model.cpp test_log.cpp
    test_mesh_edges.cpp test_speech_bubble.cpp test_anim.cpp test_decision_tree.cpp test_sequence.cpp test_bbmodel.cpp
    test_data_table.cpp test_grid_map.cpp test_grid_mesh.cpp test_physics.cpp test_brushes.cpp
    test_collision_tiles.cpp test_portal_math.cpp test_areas.cpp test_area_lighting.cpp test_area_stream.cpp
    test_area_cull.cpp test_heightfield_chunks.cpp test_chunk_stream.cpp test_chunk_render.cpp
    test_chunk_scatter.cpp test_chunk_lighting.cpp test_gltf_model.cpp test_scene_level.cpp test_debug_draw.cpp test_primitives.cpp test_scene_machine.cpp test_parallel_task.cpp test_ui_panels.cpp test_relative_windows.cpp test_reflect.cpp test_prefab_files.cpp test_input_commands.cpp
    # engine modules
    test_pixelcam.cpp
    test_sprites.cpp test_sprites8.cpp
    test_tiles.cpp
    test_view_ray.cpp
    test_scene_node.cpp
    test_occupancy.cpp
    test_flowfield.cpp
    test_combat.cpp test_loot.cpp test_particles.cpp
    test_audio.cpp
    # the editor library
    test_level_files.cpp test_gizmo3d.cpp test_cad_geometry.cpp test_area_view.cpp test_chunk_view.cpp)
set(game_test_files
    test_doors.cpp test_conversation.cpp test_sleep.cpp test_area_entities.cpp test_entity_props.cpp
    test_terrain_shape.cpp test_bb_models.cpp test_chunk_entities.cpp)
set(regression_test_files
    regression/test_render_pipeline.cpp) # the render pipeline's guardrails (docs/design/RENDER_PIPELINE.md)

function(dangine_unit_tests exe label)
    add_executable(${exe} test_main.cpp ${ARGN})
    target_compile_definitions(${exe} PRIVATE DANGINE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    # Tests may reach into engine internals (src/) for pure-logic units.
    target_include_directories(${exe} PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
    target_link_libraries(${exe} PRIVATE DANgine::engine DANgine::editor DANgine::flowfield DANgine::ui doctest::doctest nlohmann_json::nlohmann_json SDL3::SDL3)
    foreach(file IN LISTS ARGN)
        get_filename_component(stem ${file} NAME_WE)
        get_filename_component(name ${file} NAME) # a file in a subfolder: matched by its name alone
        string(REGEX REPLACE "^test_" "" stem ${stem})
        add_test(NAME ${label}.${stem} COMMAND ${exe} -sf=*${name})
        set_tests_properties(${label}.${stem} PROPERTIES LABELS ${label})
    endforeach()
endfunction()

dangine_unit_tests(engine_tests engine ${engine_test_files})
target_link_libraries(engine_tests PRIVATE DANgine::sprites8 DANgine::tiles DANgine::occupancy DANgine::combat DANgine::loot DANgine::particles) # engine modules' tests
dangine_unit_tests(regression_tests regression ${regression_test_files})
if(TARGET sandbox_game)
    dangine_unit_tests(game_tests game ${game_test_files})
    target_include_directories(game_tests PRIVATE ${PROJECT_SOURCE_DIR}/game/sandbox/src)
    target_link_libraries(game_tests PRIVATE sandbox_game)
    add_dependencies(game_tests sandbox_assets)
endif()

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
        set_tests_properties(scenario.${scenario_name} PROPERTIES LABELS "game;scenario" TIMEOUT 120)
    endforeach()
    # The full level 1-5 run plays ~23k updates: label release, run only on a release build
    # (ctest --preset release or --preset playthrough); every debug preset leaves it out.
    set_tests_properties(scenario.playthrough PROPERTIES TIMEOUT 400 LABELS "game;scenario;release")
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
    # One seeded fault end to end: headless export exits non-zero and writes no .glb. The other QC
    # rules are checked inside one Blender run by blender.qc_rules.
    add_test(NAME blender.fault_exit
             COMMAND ${CMAKE_COMMAND} -DBLENDER=${BLENDER_EXE} -DSCRIPT=${blender_tools}/make_fixture.py
                     -DFAULT=orphan -DOUT=${bl_out}/fault_orphan.glb "-DEXPECT=stray_rock: is in no AREA_ collection"
                     -P ${blender_tools}/tests/expect_fail.cmake)
    set_tests_properties(blender.fixture blender.fixture_glb blender.export_level blender.check_only
                         blender.checked_in_glb blender.qc_rules blender.fault_exit PROPERTIES LABELS "blender" TIMEOUT 120)
else()
    message(STATUS "Blender not found (tools/Blender/blender.cmd): blender.* tests skipped")
endif()
