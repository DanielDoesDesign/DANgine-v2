# Sandbox: a test game on top of the engine. Links only the engine's public target.
# The game is a library with two front doors: sandbox (the game) and dangine-editor (the same
# game opened straight into the level editor, four panels).
find_package(nlohmann_json CONFIG REQUIRED)
find_package(blend2d CONFIG REQUIRED) # the editor's ortho views: vector drawing

add_library(sandbox_game STATIC
    src/area_stream.cpp
    src/area_cull.cpp
    src/area_entities.cpp
    src/area_view.cpp
    src/chunk_view.cpp
    src/assets.cpp
    src/rigs.cpp
    src/biomes.cpp
    src/chunk_entities.cpp
    src/chunk_stream.cpp
    src/blocks.cpp
    src/chunk_render.cpp
    src/cad_geometry.cpp
    src/chunk_lighting.cpp
    src/chunk_scatter.cpp
    src/conversation.cpp
    src/cutscene.cpp
    src/dialogue.cpp
    src/dungeons.cpp
    src/entity_props.cpp
    src/game_data.cpp
    src/errands.cpp
    src/gallery.cpp
    src/bindings.cpp
    src/editor.cpp
    src/editor_gizmo.cpp
    src/editor_settings.cpp
    src/editor_tools.cpp
    src/editor_vertical.cpp
    src/editor_tables.cpp
    src/gizmo3d.cpp
    src/editor_ortho.cpp
    src/editor_areas.cpp
    src/dungeon_gates.cpp
    src/command_doc.cpp
    src/menu.cpp
    src/settings.cpp
    src/probe.cpp
    src/hud.cpp
    src/levels.cpp
    src/level_files.cpp
    src/main.cpp
    src/prefabs.cpp
    src/quests.cpp
    src/progression.cpp
    src/player.cpp
    src/sandbox_tools.cpp
    src/sleep.cpp
    src/doors.cpp
    src/systems.cpp
    src/terrain_shape.cpp
    src/thumbnails.cpp
    src/town.cpp
    src/loot.cpp
    src/vector_canvas.cpp
    src/weapons.cpp
)
# The level editor saves to the source tree too, so edits survive the next build's asset copy.
target_compile_definitions(sandbox_game PRIVATE SANDBOX_SOURCE_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/assets")
target_link_libraries(sandbox_game PUBLIC DANgine::engine nlohmann_json::nlohmann_json blend2d::blend2d)

add_executable(sandbox src/entry_game.cpp)
target_link_libraries(sandbox PRIVATE sandbox_game)
add_executable(dangine-editor src/entry_editor.cpp)
target_link_libraries(dangine-editor PRIVATE sandbox_game)

# Copy assets next to the executable on every build (they are tiny; a data-only edit needs no relink).
add_custom_target(sandbox_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:sandbox>/assets
    COMMENT "Copying sandbox assets")
add_dependencies(sandbox sandbox_assets)
add_dependencies(dangine-editor sandbox_assets)
