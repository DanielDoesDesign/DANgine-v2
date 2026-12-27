cmake_minimum_required(VERSION 3.25)
project(DANgine VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# All executables land next to each other, with the compiled shaders.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(DANGINE_SHADER_OUT_DIR ${CMAKE_BINARY_DIR}/bin/shaders)
# The editor's UI fonts (editor_look.h), copied next to each game's executables as fonts/.
set(DANGINE_FONTS_DIR ${CMAKE_SOURCE_DIR}/engine/assets/fonts)

option(DANGINE_BUILD_TESTS "Build unit tests" ON)
# The games (docs/GAME_LAYOUT.md). The sandbox is parked during the Squadfare port: build it with
# -DDANGINE_BUILD_SANDBOX=ON when asked, or after engine changes that touch it.
option(DANGINE_BUILD_SANDBOX "Build the sandbox game" OFF)
option(DANGINE_BUILD_SQUADFARE "Build Squadfare" ON)
# Squadfare's scenarios are parked until there is a playable slice (port/PARKED_TESTS.md).
option(DANGINE_SQUADFARE_SCENARIOS "Register Squadfare's scenario tests" OFF)
# The level editor in a game's executables (F4 on the live level, the studio exe). Debug builds have
# it; the release preset turns it off, so a shipped game holds no editor code (docs/GAME_LAYOUT.md).
option(DANGINE_EDITOR "Link the level editor into the games (F4, the studio executables)" ON)

if(DANGINE_BUILD_TESTS)
    enable_testing() # before the games: each registers its own tests
endif()

add_subdirectory(engine)

if(DANGINE_BUILD_SANDBOX)
    add_subdirectory(game/sandbox)
endif()
if(DANGINE_BUILD_SQUADFARE)
    add_subdirectory(game/squadfare)
endif()

add_subdirectory(docs)

if(DANGINE_BUILD_TESTS)
    add_subdirectory(tests)
endif()
