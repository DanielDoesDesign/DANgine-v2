# Engine modules: opt-in libraries for specialised systems (docs/GAME_LAYOUT.md, "Engine modules").
# A module lives in engine/modules/<name>/ with include/dangine/<name>/ (its API) and src/; it links the
# engine core and is linked only by the games that use it, which register it in their onInit.
#   dangine_module(<name> <sources...>)   ->  target dangine_<name>, alias DANgine::<name>
function(dangine_module name)
    add_library(dangine_${name} STATIC ${ARGN})
    add_library(DANgine::${name} ALIAS dangine_${name})
    target_include_directories(dangine_${name}
        PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/engine/src)
    target_link_libraries(dangine_${name} PUBLIC dangine)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(dangine_${name} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-missing-designated-field-initializers)
    endif()
    if(WIN32)
        target_compile_definitions(dangine_${name} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    endif()
endfunction()

# Every module folder with a CMakeLists.txt.
file(GLOB module_dirs LIST_DIRECTORIES true ${CMAKE_CURRENT_SOURCE_DIR}/*)
foreach(dir IN LISTS module_dirs)
    if(IS_DIRECTORY ${dir} AND EXISTS ${dir}/CMakeLists.txt)
        add_subdirectory(${dir})
    endif()
endforeach()
