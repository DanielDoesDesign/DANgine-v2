# DANgine engine: a static library that games link against.

find_package(SDL3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(httplib CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_package(Jolt CONFIG REQUIRED) # collision (CollisionWorld, physics.md)
find_package(spdlog CONFIG REQUIRED) # the log's stdout and file outputs (log.h, docs/engine/log.md)
find_package(blend2d CONFIG REQUIRED) # vector drawing: draw.h's Blend2D backend, the editor's ortho views (vector_canvas.h)
find_path(CGLTF_INCLUDE_DIR cgltf.h REQUIRED) # header-only: Blender .glb levels (gltf_model.h)
find_path(MINIAUDIO_INCLUDE_DIR miniaudio.h REQUIRED) # header-only: the audio service's default backend (audio.md)

add_library(dangine STATIC
    src/core/log.cpp
    src/core/guard.cpp
    src/core/cvar.cpp
    src/core/console.cpp
    src/core/engine.cpp
    src/core/engine_loop.cpp
    src/core/engine_events.cpp
    src/core/engine_frame.cpp
    src/core/engine_cvars.cpp
    src/core/engine_commands.cpp
    src/core/command_line.cpp
    src/core/mcp_bridge.cpp
    src/core/debug_reports.cpp
    src/core/input.cpp
    src/core/services.cpp
    src/audio/audio.cpp
    src/audio/null_audio.cpp
    src/audio/simulated_audio.cpp
    src/audio/sound_events.cpp
    src/audio/sound_emitter.cpp
    src/audio/music_player.cpp
    src/audio/miniaudio_audio.cpp
    src/audio/miniaudio_impl.c
    src/core/jobs.cpp
    src/core/folder_dialog.cpp
    src/core/parallel_task.cpp
    src/core/profiler.cpp
    src/render/camera.cpp
    src/render/stages.cpp
    src/render/pipeline_guards.cpp
    src/render/debug_draw.cpp
    src/render/draw.cpp
    src/render/primitives.cpp
    src/render/pixelcam/pixel_math.cpp
    src/render/pixelcam/pixel_camera.cpp
    src/render/pixelcam/screen_sprite.cpp
    src/render/draw_renderer.cpp
    src/render/vector_canvas.cpp
    src/render/portal_math.cpp
    src/render/texture_loader.cpp
    src/world/grid_map.cpp
    src/world/grid_mesh.cpp
    src/physics/collision.cpp
    src/physics/player_controller.cpp
    src/render/render_util.cpp
    src/render/mesh_edges.cpp
    src/render/ui_batch.cpp
    src/render/sprite_batch.cpp
    src/assets/obj_model.cpp
    src/assets/gltf_model.cpp
    src/assets/vox_model.cpp
    src/anim/anim.cpp
    src/anim/sequence.cpp
    src/anim/bbmodel.cpp
    src/world/dungeon_gen.cpp
    src/world/heightfield.cpp
    src/world/areas.cpp
    src/world/scene_level.cpp
    src/render/gl/gl_backend.cpp
    src/ui/overlay.cpp
    src/ui/console_view.cpp
    src/ui/boxed_art.cpp
    src/ui/engine_menu.cpp
    src/ui/settings_dialog.cpp
    src/ui/rich_text.cpp
    src/ui/imgui_look.cpp
    src/ui/ui_preview.cpp
    src/ui/relative_windows.cpp
    src/devtools/mcp_protocol.cpp
    src/devtools/mcp_server.cpp
    src/devtools/tools.cpp
    src/devtools/control.cpp
    src/devtools/watch.cpp
    src/devtools/script.cpp
    src/devtools/perf_watch.cpp
    src/devtools/ui_items.cpp
    src/data/data_table.cpp
    src/data/data_tables.cpp
    src/data/reflect.cpp
    src/data/tweaks.cpp
    src/ui/control_indicator.cpp
    src/ui/fps_counter.cpp
    src/ui/speech_bubble.cpp
    src/scene/assets.cpp
    src/scene/game_host.cpp
    src/scene/conversation.cpp
    src/scene/quests.cpp
    src/scene/errands.cpp
    src/scene/cutscene.cpp
    src/scene/dialogue.cpp
    src/scene/probe.cpp
    src/scene/menu.cpp
    src/scene/command_doc.cpp
    src/scene/settings.cpp
    src/scene/bindings.cpp
    src/scene/input_commands.cpp
    src/scene/player.cpp
    src/scene/agent.cpp
    src/ai/brain.cpp
    src/ai/brain_trace.cpp
    src/camera/active_camera.cpp
    src/camera/base_camera.cpp
    src/camera/camera_lens.cpp
    src/camera/fps_camera.cpp
    src/camera/iso_camera.cpp
    src/camera/view_ray.cpp
    src/ai/navigation.cpp
    src/scene/levels.cpp
    src/scene/environment.cpp
    src/scene/light_prefabs.cpp
    src/scene/prefab_files.cpp
    src/scene/primitive_prefabs.cpp
    src/scene/design.cpp
    src/scene/look_references.cpp
    src/scene/prefab_look.cpp
    src/scene/water_prefabs.cpp
    src/scene/area_entities.cpp
    src/scene/area_stream.cpp
    src/scene/chunk_entities.cpp
    src/scene/chunk_render.cpp
    src/scene/chunk_lighting.cpp
    src/scene/chunk_scatter.cpp
    src/scene/chunk_stream.cpp
    src/scene/sleep.cpp
    src/scene/blocks.cpp
    src/scene/area_cull.cpp
    src/scene/terrain_shape.cpp
    src/scene/biomes.cpp
    src/scene/rigs.cpp
    src/scene/scene_commands.cpp
    src/scene/tweak_commands.cpp
    src/scene/scene_machine.cpp
    src/scene/intro.cpp
    src/scene/scene_node.cpp
    src/scene/scene_tree.cpp
    src/scene/core_reflection.cpp
    src/scene/core_systems.cpp
    src/scene/model_standin.cpp
    src/scene/message_log.cpp
    src/scene/scene_helpers.cpp
    src/scene/component_shapes.cpp
    src/scene/scene_tools.cpp
)
add_library(DANgine::engine ALIAS dangine)

target_include_directories(dangine
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${Stb_INCLUDE_DIR} ${CGLTF_INCLUDE_DIR} ${MINIAUDIO_INCLUDE_DIR}
)
target_compile_definitions(dangine PRIVATE MA_NO_ENCODING MA_NO_GENERATION) # miniaudio: playback only
# miniaudio's own code: its warnings are not ours.
set_source_files_properties(src/audio/miniaudio_impl.c PROPERTIES COMPILE_OPTIONS "-w")
target_compile_features(dangine PUBLIC cxx_std_20)
# The engine menu (F2) is in debug builds only; release builds have none (engine_menu.h).
target_compile_definitions(dangine PRIVATE DANGINE_VERSION="${PROJECT_VERSION}" $<$<CONFIG:Debug>:DANGINE_ENGINE_MENU>)
# vcpkg's debug Jolt is built with JPH_DEBUG and its asserts on (not exported); they change its class layouts.
target_compile_definitions(dangine PRIVATE "$<$<CONFIG:Debug>:JPH_DEBUG;JPH_ENABLE_ASSERTS>")
target_link_libraries(dangine
    PUBLIC  glm::glm imgui::imgui nlohmann_json::nlohmann_json # level JSON is part of the API
            blend2d::blend2d # vector_canvas.h
    PRIVATE SDL3::SDL3 glad::glad httplib::httplib Jolt::Jolt spdlog::spdlog
)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    # Tables of settings, items and steps leave fields at their defaults on purpose (designated initializers).
    target_compile_options(dangine PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-missing-designated-field-initializers)
endif()
if(WIN32)
    target_compile_definitions(dangine PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(dangine PRIVATE dbghelp) # Windows' own: the call stack in crash reports (debug_reports.cpp)
endif()

# ---- The engine executable: the engine without a game (engine menu open) ----
add_executable(dangine_engine app/main.cpp)
set_target_properties(dangine_engine PROPERTIES OUTPUT_NAME dangine) # dangine.exe (the library is dangine.lib)
target_link_libraries(dangine_engine PRIVATE dangine)

# ---- The engine includes no game header (checked on every build) -----------
add_custom_target(dangine_include_check ALL
    COMMAND ${CMAKE_COMMAND} -DENGINE_DIR=${CMAKE_CURRENT_SOURCE_DIR} -DGAMES_DIR=${PROJECT_SOURCE_DIR}/game
            -P ${CMAKE_CURRENT_SOURCE_DIR}/check_includes.cmake
    COMMENT "Checking that the engine includes no game header"
    VERBATIM)
add_dependencies(dangine dangine_include_check)

# ---- Editor ---------------------------------------------------------------
# The level editor and its tools: a second library. Tools that edit levels link it; a shipping
# game links only dangine.
add_library(dangine_editor STATIC
    # sources
    src/editor/editor_commands.cpp
    src/editor/audio_player.cpp
    src/editor/asset_index.cpp
    src/editor/asset_picker.cpp
    src/editor/model_preview.cpp
    src/editor/asset_viewer.cpp
    src/editor/mockup.cpp
    src/editor/mockup_view.cpp
    src/editor/mockup_references.cpp
    src/editor/mockup_scene.cpp
    src/editor/level_picker.cpp
    src/editor/editor_environment.cpp
    src/editor/editor_areas.cpp
    src/editor/editor_ortho.cpp
    src/editor/editor_vertical.cpp
    src/editor/editor_settings.cpp
    src/editor/editor_scene_tree.cpp
    src/editor/editor_studio_tabs.cpp
    src/editor/brain_view.cpp
    src/editor/reflect_widgets.cpp
    src/editor/scale_field.cpp
    src/editor/bench.cpp
    src/editor/entity_tab.cpp
    src/editor/entity_components_ui.cpp
    src/editor/source_reader.cpp
    src/editor/open_source.cpp
    src/editor/component_index.cpp
    src/editor/type_docs_ui.cpp
    src/editor/component_catalogue.cpp
    src/editor/asset_pickers.cpp
    src/editor/editor_tweaks.cpp
    src/editor/editor_gizmo.cpp
    src/editor/editor_parents.cpp
    src/editor/editor_tools.cpp
    src/editor/editor_place.cpp
    src/editor/editor_ghost.cpp
    src/editor/editor_state.cpp
    src/editor/editor_unsaved.cpp
    src/editor/legacy/tools_panel.cpp
    src/editor/quick_edit.cpp
    src/editor/profiler_window.cpp
    src/editor/frames.cpp
    src/editor/editor_look.cpp
    src/editor/frame_graph.cpp
    src/editor/workspaces.cpp
    src/editor/editor_workspaces.cpp
    src/editor/editor_view.cpp
    src/editor/editor.cpp
    src/editor/editor_host.cpp
    src/editor/thumbnails.cpp
    src/editor/chunk_view.cpp
    src/editor/area_view.cpp
    src/editor/data_tables_window.cpp
    src/editor/entity_props.cpp
    src/editor/level_files.cpp
    src/editor/cad_geometry.cpp
    src/editor/gizmo3d.cpp
)
add_library(DANgine::editor ALIAS dangine_editor)
target_include_directories(dangine_editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
    # D1, the editor overlay's API (dangine/editor/overlay.h): exported by the editor library alone, so a
    # game's editor layer reaches it and a game does not (docs/design/RENDER_PIPELINE.md).
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/editor/overlay/include)
target_link_libraries(dangine_editor PUBLIC dangine)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    # Tool and option tables leave fields at their defaults on purpose (designated initializers).
    target_compile_options(dangine_editor PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-missing-designated-field-initializers)
endif()
if(WIN32)
    target_compile_definitions(dangine_editor PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

# ---- Modules ----------------------------------------------------------------
# Opt-in engine libraries (docs/GAME_LAYOUT.md): a specialised system a game links only if it uses it.
add_subdirectory(modules)

# ---- Shaders --------------------------------------------------------------
# GLSL 4.60 sources, compiled by the driver at startup. Copied next to the executable.
set(DANGINE_SHADERS
    fullscreen.vert
    blit.frag
    test_pattern.frag
    world.vert
    world.frag
    ui.vert
    ui.frag
    sky.frag
    overlay.vert
    overlay.frag
    overlay_composite.frag
)
set(shader_outputs "")
foreach(name IN LISTS DANGINE_SHADERS)
    set(src ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${name})
    set(dst ${DANGINE_SHADER_OUT_DIR}/${name})
    add_custom_command(
        OUTPUT ${dst}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${src} ${dst}
        DEPENDS ${src}
        COMMENT "Shader ${name}"
        VERBATIM)
    list(APPEND shader_outputs ${dst})
endforeach()

add_custom_target(dangine_shaders ALL DEPENDS ${shader_outputs})
add_dependencies(dangine dangine_shaders)
