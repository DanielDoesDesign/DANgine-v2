// squadfare-editor.exe (debug builds only): the same game, opened in the editor studio. Tab plays the
// level from its player start; Tab or Esc comes back.
#include "editor/squadfare_editor.h"
#include "squadfare.h"

int main(int argc, char** argv) {
    squadfare::Squadfare game;
    return dangine::runGameWithEditor(game, squadfare::editorLayer(), dangine::EditorStart::Studio, squadfare::gameRun(true), argc, argv);
}
