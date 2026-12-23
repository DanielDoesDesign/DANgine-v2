# DANgine engine: a static library that games link against.

find_package(SDL3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(glad CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(httplib CONFIG REQUIRED)
find_package(Stb REQUIRED)

add_library(dangine STATIC
    src/core/log.cpp
    src/core/cvar.cpp
    src/core/console.cpp
    src/core/engine.cpp
    src/render/render_util.cpp
    src/render/gl/gl_backend.cpp
    src/render/sdlgpu/sdlgpu_backend.cpp
    src/ui/overlay.cpp
    src/devtools/mcp_protocol.cpp
    src/devtools/mcp_server.cpp
    src/devtools/tools.cpp
    src/devtools/control.cpp
    src/ui/control_indicator.cpp
)
add_library(DANgine::engine ALIAS dangine)

target_include_directories(dangine
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${Stb_INCLUDE_DIR}
)
target_compile_features(dangine PUBLIC cxx_std_20)
target_link_libraries(dangine
    PUBLIC  glm::glm
    PRIVATE SDL3::SDL3 imgui::imgui glad::glad nlohmann_json::nlohmann_json httplib::httplib
)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(dangine PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
if(WIN32)
    target_compile_definitions(dangine PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

# ---- Shaders --------------------------------------------------------------
# One GLSL source set. Raw sources (+ GL prefix) are copied for the OpenGL backend;
# each is also prefixed for SPIR-V and compiled with glslangValidator for SDL_GPU.
find_program(GLSLANG_VALIDATOR glslangValidator
    HINTS "${VCPKG_INSTALLED_DIR}/${VCPKG_HOST_TRIPLET}/tools/glslang"
    REQUIRED)

set(DANGINE_SHADERS
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/fullscreen.vert
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/blit.frag
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/test_pattern.frag
)
set(prefix_gl    ${CMAKE_CURRENT_SOURCE_DIR}/shaders/prefix_gl.glsl)
set(prefix_spirv ${CMAKE_CURRENT_SOURCE_DIR}/shaders/prefix_spirv.glsl)
set(gen_dir ${CMAKE_BINARY_DIR}/shadergen)

set(shader_outputs ${DANGINE_SHADER_OUT_DIR}/prefix_gl.glsl)
add_custom_command(
    OUTPUT ${DANGINE_SHADER_OUT_DIR}/prefix_gl.glsl
    COMMAND ${CMAKE_COMMAND} -E make_directory ${DANGINE_SHADER_OUT_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${prefix_gl} ${DANGINE_SHADER_OUT_DIR}/
    DEPENDS ${prefix_gl}
    COMMENT "Copying GL shader prefix")

foreach(src IN LISTS DANGINE_SHADERS)
    get_filename_component(name ${src} NAME)
    set(gen ${gen_dir}/${name})
    set(spv ${DANGINE_SHADER_OUT_DIR}/${name}.spv)
    set(raw ${DANGINE_SHADER_OUT_DIR}/${name})
    add_custom_command(
        OUTPUT ${spv} ${raw}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${gen_dir} ${DANGINE_SHADER_OUT_DIR}
        COMMAND ${CMAKE_COMMAND} -DPREFIX=${prefix_spirv} -DSRC=${src} -DOUT=${gen}
                -P ${PROJECT_SOURCE_DIR}/cmake/concat_shader.cmake
        COMMAND ${GLSLANG_VALIDATOR} -V --quiet ${gen} -o ${spv}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${src} ${raw}
        DEPENDS ${src} ${prefix_spirv} ${PROJECT_SOURCE_DIR}/cmake/concat_shader.cmake
        COMMENT "Shader ${name}"
        VERBATIM)
    list(APPEND shader_outputs ${spv} ${raw})
endforeach()

add_custom_target(dangine_shaders ALL DEPENDS ${shader_outputs})
add_dependencies(dangine dangine_shaders)
