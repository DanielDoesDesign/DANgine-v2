# The isolation proof (docs/design/ENGINE_SPLIT.md, step 7): an app that links only the engine and
# its editor library, with no game code, in a folder of its own (its shaders and its own assets, not
# the sandbox's). Its scenario edits a level, saves it and plays the saved file.
add_executable(engine_only main.cpp)
target_link_libraries(engine_only PRIVATE DANgine::engine DANgine::editor)
set(engine_only_dir ${CMAKE_BINARY_DIR}/engine_only)
set_target_properties(engine_only PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${engine_only_dir})
add_custom_command(TARGET engine_only POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${DANGINE_SHADER_OUT_DIR} ${engine_only_dir}/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets ${engine_only_dir}/assets
    COMMENT "engine_only: shaders and assets")
add_dependencies(engine_only dangine_shaders)

add_test(NAME engine_only.edit_save_play
         COMMAND engine_only --no-mcp +r_vsync 0 --script ${CMAKE_CURRENT_SOURCE_DIR}/scenario.json --script-exit --hidden
         WORKING_DIRECTORY ${engine_only_dir})
set_tests_properties(engine_only.edit_save_play PROPERTIES LABELS "engine;scenario" TIMEOUT 120)
