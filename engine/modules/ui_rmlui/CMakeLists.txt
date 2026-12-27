# dangine_ui_rmlui: the RmlUi backend for dangine_ui (docs/engine/ui.md). RmlUi (HTML/CSS-like retained
# UI, MIT, vcpkg `rmlui`) draws through the renderer's 2D triangles; panels become RML documents styled
# from the theme. A game links it and calls ui_rmlui::registerBackend() to offer "rmlui".
find_package(RmlUi CONFIG REQUIRED)
dangine_module(ui_rmlui
    src/rmlui_backend.cpp
    src/rmlui_interfaces.cpp
    src/rml_document.cpp
)
target_link_libraries(dangine_ui_rmlui PUBLIC dangine_ui PRIVATE RmlUi::RmlUi)
