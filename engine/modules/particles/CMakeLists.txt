# dangine_particles: sprite particles: bursts, and effects as data (emitters, curves, trails), simulated
# in the fixed tick and drawn as camera-facing dithered sprites (docs/engine/particles.md).
dangine_module(particles
    src/effect.cpp
    src/particles.cpp
)

# dangine_particles_editor: the studio's Effects tab (effects_editor.h). Linked by games' editor
# layers only; it brings ImPlot (the size curve).
find_package(implot CONFIG REQUIRED)
add_library(dangine_particles_editor STATIC src/effects_editor.cpp)
add_library(DANgine::particles_editor ALIAS dangine_particles_editor)
target_link_libraries(dangine_particles_editor PUBLIC dangine_particles DANgine::editor PRIVATE implot::implot)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(dangine_particles_editor PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-missing-designated-field-initializers)
endif()
if(WIN32)
    target_compile_definitions(dangine_particles_editor PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()
