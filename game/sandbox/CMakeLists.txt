# Sandbox: a test game on top of the engine. Links only the engine's public target.
add_executable(sandbox src/main.cpp)
target_link_libraries(sandbox PRIVATE DANgine::engine)
