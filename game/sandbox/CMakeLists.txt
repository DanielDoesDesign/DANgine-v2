# Sandbox: a test game on top of the engine. Links only the engine's public target.
add_executable(sandbox src/main.cpp)
target_link_libraries(sandbox PRIVATE DANgine::engine)

# Copy assets next to the executable (re-copied on every build; they are tiny).
add_custom_command(TARGET sandbox POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:sandbox>/assets
    COMMENT "Copying sandbox assets")
