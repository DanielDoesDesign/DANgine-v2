# dangine_ui: the game's UI on RmlUi (docs/engine/ui.md). RmlUi (HTML/CSS-like retained UI, MIT, vcpkg
# `rmlui` with FreeType) draws through the renderer's 2D triangles. A panel is a .rml document (with
# its .rcss) in the game's assets/ui/panels/, a theme an .rcss in assets/ui/themes/; one mediator per
# open panel (C++, the game's) talks to the game; the panel manager stacks the open panels. The
# editor and debug panels stay on Dear ImGui.
find_package(RmlUi CONFIG REQUIRED)
dangine_module(ui
    src/ui.cpp
    src/panel_manager.cpp
    src/rmlui_interfaces.cpp
    src/ui_preview.cpp
    src/ui_sounds.cpp
)
target_link_libraries(dangine_ui PUBLIC RmlUi::RmlUi)
