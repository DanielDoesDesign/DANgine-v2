#include "editor/squadfare_editor.h"

#include <dangine/files.h>

namespace squadfare {

dangine::EditorLayer editorLayer() {
    dangine::setSourceAssets(SQUADFARE_SOURCE_ASSETS); // saved levels survive the next build's asset copy
    dangine::EditorLayer layer;                        // nothing of Squadfare's own yet
    return layer;
}

} // namespace squadfare
