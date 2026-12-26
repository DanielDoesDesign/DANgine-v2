#include "editor/squadfare_editor.h"

#include <dangine/files.h>

namespace squadfare {

dangine::EditorLayer editorLayer() {
    dangine::setSourceAssets(SQUADFARE_SOURCE_ASSETS); // saved levels survive the next build's asset copy
    dangine::EditorLayer layer;
    // The 3D viewport looks as the game does: the locked iso camera (pan, zoom); the fly key flies.
    layer.view = dangine::EditorViewMode::Iso;
    layer.studioView = dangine::EditorViewMode::Iso;
    return layer;
}

} // namespace squadfare
