# dangine_ui: the game's UI on swappable libraries (docs/engine/ui.md, docs/design/UI.md). A panel is
# plain data (panel.h) that names no library; one mediator per open panel talks to the game; the panel
# manager stacks the open panels; a theme styles them; a UiBackend (the Bridge) builds, draws and reads
# them. The draw.h backend ("draw") is built in; each library's backend is its own module (ui_rmlui).
# The editor and debug panels stay on Dear ImGui.
dangine_module(ui
    src/panel.cpp
    src/theme.cpp
    src/backend.cpp
    src/panel_manager.cpp
    src/draw_backend.cpp
)
