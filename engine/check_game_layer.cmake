# A game's layer includes no editor header (docs/GAME_LAYOUT.md): fails the build if any file under
# the game's src/, outside src/editor/, includes <dangine/editor/...> or one of the game's editor/ headers.
# A release build (DANGINE_EDITOR off) then cannot depend on the editor.
#   cmake -DGAME_SRC=<game>/src -P check_game_layer.cmake
file(GLOB_RECURSE files "${GAME_SRC}/*.h" "${GAME_SRC}/*.hpp" "${GAME_SRC}/*.cpp")
set(bad "")
foreach(f IN LISTS files)
    file(RELATIVE_PATH rel "${GAME_SRC}" "${f}")
    if(rel MATCHES "^editor/")
        continue()
    endif()
    file(STRINGS "${f}" lines REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"](dangine/editor/|editor/)")
    foreach(line IN LISTS lines)
        list(APPEND bad "${f}: ${line}")
    endforeach()
endforeach()
if(bad)
    list(JOIN bad "\n  " text)
    message(FATAL_ERROR "the game layer includes editor headers (they belong in src/editor/):\n  ${text}")
endif()
