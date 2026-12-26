# Squadfare: the port of the Godot game (docs/design/SQUADFARE.md). A library with two front doors:
# squadfare (the game) and squadfare-editor (the same game opened in the level editor).
# It builds into a folder of its own (build/<preset>/squadfare/) with its shaders and assets, so it
# never shares bin/assets with another game (docs/GAME_LAYOUT.md).
add_library(squadfare_game STATIC
    src/main.cpp
)
# The level editor saves to the source tree too, so edits survive the next build's asset copy.
target_compile_definitions(squadfare_game PRIVATE SQUADFARE_SOURCE_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/assets")
target_link_libraries(squadfare_game PUBLIC DANgine::engine DANgine::editor)

set(squadfare_dir ${CMAKE_BINARY_DIR}/squadfare)
add_executable(squadfare src/entry_game.cpp)
target_link_libraries(squadfare PRIVATE squadfare_game)
add_executable(squadfare-editor src/entry_editor.cpp)
target_link_libraries(squadfare-editor PRIVATE squadfare_game)
set_target_properties(squadfare squadfare-editor PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${squadfare_dir})

# Shaders and assets next to the executables on every build (a data-only edit needs no relink).
add_custom_target(squadfare_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${DANGINE_SHADER_OUT_DIR} ${squadfare_dir}/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets ${squadfare_dir}/assets
    COMMENT "Copying Squadfare shaders and assets")
add_dependencies(squadfare_assets dangine_shaders)
add_dependencies(squadfare squadfare_assets)
add_dependencies(squadfare-editor squadfare_assets)

# Scenarios: each tests/scenarios/*.json runs in the real game (window + GPU, hidden), label squadfare.
# Run them all with ctest --preset squadfare, or one live over MCP with run_script {"file": ...}.
if(DANGINE_BUILD_TESTS)
    file(GLOB scenario_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/*.json)
    foreach(scenario IN LISTS scenario_files)
        get_filename_component(scenario_name ${scenario} NAME_WE)
        # editor_*.json run in squadfare-editor, the rest in squadfare.
        set(exe squadfare)
        if(scenario_name MATCHES "^editor_")
            set(exe squadfare-editor)
        endif()
        add_test(NAME squadfare.${scenario_name}
                 COMMAND ${exe} --no-mcp +r_vsync 0 --script ${scenario} --script-exit --hidden
                 WORKING_DIRECTORY ${squadfare_dir})
        set_tests_properties(squadfare.${scenario_name} PROPERTIES LABELS "squadfare;scenario" TIMEOUT 120)
    endforeach()
endif()
