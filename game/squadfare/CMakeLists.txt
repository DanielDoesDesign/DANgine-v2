# Squadfare: the port of the Godot game (docs/design/SQUADFARE.md), laid out as docs/GAME_LAYOUT.md says.
#   squadfare_game     src/ (not src/editor/): the game layer, what the final game plays. Never links the editor.
#   squadfare_editor   src/editor/: the game's additions to the engine's editor (DANGINE_EDITOR builds only).
#   squadfare          entry/game.cpp: the game; in DANGINE_EDITOR builds Tab opens the editor on the live level.
#   squadfare-editor   entry/editor.cpp (DANGINE_EDITOR builds only): the same game, opened in the studio.
# Both executables build into a folder of their own (build/<preset>/squadfare/) with the shaders and assets.
add_library(squadfare_game STATIC
    src/squadfare.cpp
    src/data/reflection.cpp
    src/scenes/level_state.cpp
    src/scenes/paused_state.cpp
    src/scenes/settings_state.cpp
    src/scenes/loading_state.cpp
    src/scenes/menu_state.cpp
    src/combat/combat.cpp
    src/combat/combat_sounds.cpp
    src/common/damage_labels.cpp
    src/common/death.cpp
    src/common/death_drop.cpp
    src/common/dot_sprite.cpp
    src/common/ground.cpp
    src/common/hit_flash.cpp
    src/common/hurtbox.cpp
    src/gameplay_elements/flag.cpp
    src/gameplay_elements/foliage.cpp
    src/gameplay_elements/gun_pickup.cpp
    src/gameplay_elements/showcase_mob.cpp
    src/gameplay_elements/props.cpp
    src/common/logging.cpp
    src/gameplay_elements/training_target.cpp
    src/guns/explosions/explosions.cpp
    src/guns/gun.cpp
    src/guns/gun_file.cpp
    src/guns/gun_controller.cpp
    src/guns/gun_visual.cpp
    src/guns/laser_rifle/laser_rifle.cpp
    src/guns/projectile_launcher.cpp
    src/guns/repair_gun/repair_gun.cpp
    src/guns/shotgun/shotgun.cpp
    src/guns/tracer.cpp
    src/guns/projectiles/projectiles.cpp
    src/guns/projectiles/projectile_looks.cpp
    src/guns/gun_looks.cpp
    src/items/dropped_item.cpp
    src/items/loot_table.cpp
    src/buildings/building.cpp
    src/buildings/building_parts.cpp
    src/buildings/building_visual.cpp
    src/buildings/economy.cpp
    src/buildings/income.cpp
    src/buildings/power.cpp
    src/buildings/actions.cpp
    src/buildings/team_assets.cpp
    src/buildings/upgradable.cpp
    src/buildings/placement.cpp
    src/buildings/spawner/spawner.cpp
    src/buildings/spawner/spawner_difficulty.cpp
    src/buildings/turret.cpp
    src/camera/camera_rig.cpp
    src/camera/zoom_keys.cpp
    src/camera/auto_zoom.cpp
    src/guns/gun_aim.cpp
    src/experimental/low_health_texels.cpp
    src/navigation/tile_navigation.cpp
    src/match/match.cpp
    src/ui/overlays/health_bars.cpp
    src/ui/overlays/overlay_zoom.cpp
    src/ui/ui_tuning.cpp
    src/ui/overlays/player_tracker.cpp
    src/interaction/carry.cpp
    src/interaction/interaction.cpp
    src/vehicles/bike.cpp
    src/items/armor.cpp
    src/items/inventory.cpp
    src/levels/level_catalog.cpp
    src/levels/level_format.cpp
    src/settings/game_settings.cpp
    src/ui/screens/level_select.cpp
    src/ui/screens/main_menu.cpp
    src/ui/screens/pause_menu.cpp
    src/ui/screens/station_screen.cpp
    src/ui/screens/widgets.cpp
    src/ui/panels/title/title_panel.cpp
    src/ui/panels/hud/hud_panel.cpp
    src/ui/panels/log/log_panel.cpp
    src/ui/panels/building_menu/building_menu.cpp
    src/ui/panels/build_menu/build_menu.cpp
    src/ui/panels/match/match_panels.cpp
    src/ui/panels/settings/settings_panel.cpp
    src/agents/agent_factory.cpp
    src/agents/respawn/respawn.cpp
    src/camera/observer.cpp
    src/agents/player_archetypes.cpp
    src/agents/brain/ai_brain.cpp
    src/agents/brain/bot_callouts.cpp
    src/agents/brain/bot_knowledge.cpp
    src/agents/brain/bot_tuning.cpp
    src/agents/brain/war_tree.cpp
    src/game_types/game_type.cpp
    src/game_types/spawn_points.cpp
    src/game_types/subject.cpp
    src/game_types/team_game.cpp
    src/game_types/ctf.cpp
    src/agents/archetypes.cpp
    src/agents/brain/melee_enemy_brain.cpp
    src/agents/brain/wander_brain.cpp
    src/agents/debug/mob_commands.cpp
    src/agents/debug/movement_debug.cpp
    src/agents/debug/debug_boxes.cpp
    src/agents/input/game_keys.cpp
    src/agents/input/player_intent.cpp
    src/agents/movement/jetpack.cpp
    src/agents/perception/perception.cpp
    src/agents/movement/move_actions.cpp
    src/agents/movement/move_rules.cpp
    src/agents/movement/mover.cpp
    src/agents/stats/stamina.cpp
    src/agents/visual/agent_visual.cpp
    src/agents/visual/proto_mesh.cpp
    src/agents/visual/torso.cpp
    src/agents/visual/visual_config.cpp
    src/agents/weapon/aim_controller.cpp
    src/agents/visual/characters.cpp
    src/agents/visual/character_looks.cpp
    src/agents/weapon/melee_attack.cpp
)
target_include_directories(squadfare_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(squadfare_game PUBLIC DANgine::engine DANgine::ui DANgine::sprites8 DANgine::tiles DANgine::occupancy DANgine::flowfield DANgine::vehicles
    DANgine::combat DANgine::loot DANgine::particles)

# The game layer includes no editor header (checked on every build).
add_custom_target(squadfare_layer_check ALL
    COMMAND ${CMAKE_COMMAND} -DGAME_SRC=${CMAKE_CURRENT_SOURCE_DIR}/src -P ${PROJECT_SOURCE_DIR}/engine/check_game_layer.cmake
    COMMENT "Checking that Squadfare's game layer includes no editor header"
    VERBATIM)
add_dependencies(squadfare_game squadfare_layer_check)

set(squadfare_dir ${CMAKE_BINARY_DIR}/squadfare)
add_executable(squadfare entry/game.cpp)
target_link_libraries(squadfare PRIVATE squadfare_game)
set(squadfare_exes squadfare)

if(DANGINE_EDITOR)
    add_library(squadfare_editor STATIC
        src/editor/squadfare_editor.cpp
        src/editor/tile_editor.cpp
        src/editor/tile_brush_panel.cpp
        src/editor/tile_view.cpp
        src/editor/spawner_panel.cpp
        src/editor/place_panel.cpp
        src/editor/zoom_settings.cpp
        src/editor/weapons_tab.cpp
        src/editor/playground_tab.cpp
        src/editor/agent_slots.cpp
        src/editor/agents_tab.cpp
        src/editor/bench_prefabs.cpp
        src/editor/game_preview.cpp
    )
    # The editor saves levels to the source tree too, so edits survive the next build's asset copy.
    target_compile_definitions(squadfare_editor PRIVATE SQUADFARE_SOURCE_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/assets")
    target_link_libraries(squadfare_editor PUBLIC squadfare_game DANgine::editor DANgine::particles_editor)

    target_compile_definitions(squadfare PRIVATE DANGINE_EDITOR)
    target_link_libraries(squadfare PRIVATE squadfare_editor)
    add_executable(squadfare-editor entry/editor.cpp)
    target_link_libraries(squadfare-editor PRIVATE squadfare_editor)
    list(APPEND squadfare_exes squadfare-editor)
endif()
set_target_properties(${squadfare_exes} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${squadfare_dir})

# Shaders and assets next to the executables on every build (a data-only edit needs no relink).
add_custom_target(squadfare_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${DANGINE_SHADER_OUT_DIR} ${squadfare_dir}/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets ${squadfare_dir}/assets
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${DANGINE_FONTS_DIR} ${squadfare_dir}/fonts
    COMMENT "Copying Squadfare shaders and assets")
add_dependencies(squadfare_assets dangine_shaders)
foreach(exe IN LISTS squadfare_exes)
    add_dependencies(${exe} squadfare_assets)
endforeach()

# Scenarios: each tests/scenarios/*.json runs in the real game (window + GPU, hidden), label squadfare.
# editor_*.json run in squadfare-editor and edit_*.json use Tab; both only in DANGINE_EDITOR builds.
# Run them all with ctest --preset squadfare, or one live over MCP with run_script {"file": ...}.
if(DANGINE_BUILD_TESTS AND DANGINE_SQUADFARE_SCENARIOS) # parked: port/PARKED_TESTS.md
    file(GLOB scenario_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/*.json)
    foreach(scenario IN LISTS scenario_files)
        get_filename_component(scenario_name ${scenario} NAME_WE)
        set(exe squadfare)
        if(scenario_name MATCHES "^editor_")
            set(exe squadfare-editor)
        endif()
        if(scenario_name MATCHES "^(editor|edit)_" AND NOT DANGINE_EDITOR)
            continue()
        endif()
        add_test(NAME squadfare.${scenario_name}
                 COMMAND ${exe} --no-mcp +r_vsync 0 +sf_menu 0 +sf_start_level small_test_arena --script ${scenario} --script-exit --hidden
                 WORKING_DIRECTORY ${squadfare_dir})
        set_tests_properties(squadfare.${scenario_name} PROPERTIES LABELS "squadfare;scenario" TIMEOUT 120)
        # maps_*.json load the exported maps, which need the tile level kind (step 8, dangine_tiles).
        if(scenario_name MATCHES "^maps_" AND NOT TARGET DANgine::tiles)
            set_tests_properties(squadfare.${scenario_name} PROPERTIES DISABLED TRUE)
        endif()
    endforeach()
    # The map exporter (tools/squadfare/, docs/squadfare/maps.md): sidecar round-trip, the committed
    # maps, and spot checks against the Squadfare source when it is on this machine.
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME squadfare.maps_exporter
                 COMMAND Python3::Interpreter -m unittest discover -s ${CMAKE_SOURCE_DIR}/tools/squadfare -p "test_*.py")
        set_tests_properties(squadfare.maps_exporter PROPERTIES LABELS "squadfare" TIMEOUT 120)
    endif()
endif()
