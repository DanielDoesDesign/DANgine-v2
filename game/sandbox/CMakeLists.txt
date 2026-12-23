# Sandbox: a test game on top of the engine. Links only the engine's public target.
find_package(nlohmann_json CONFIG REQUIRED)

add_executable(sandbox
    src/assets.cpp
    src/hud.cpp
    src/main.cpp
    src/prefabs.cpp
    src/player.cpp
    src/sandbox_tools.cpp
    src/systems.cpp
)
target_link_libraries(sandbox PRIVATE DANgine::engine nlohmann_json::nlohmann_json)

# Copy assets next to the executable (re-copied on every build; they are tiny).
add_custom_command(TARGET sandbox POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:sandbox>/assets
    COMMENT "Copying sandbox assets")
