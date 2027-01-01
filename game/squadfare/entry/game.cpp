// squadfare.exe: the game. In debug builds (DANGINE_EDITOR) the editor is a key away: Tab edits the
// live level and Tab again plays on. Release builds hold no editor code at all.
#include "squadfare.h"

#ifdef DANGINE_EDITOR
#include "editor/squadfare_editor.h"
#endif

int main(int argc, char** argv) {
    squadfare::Squadfare game;
#ifdef DANGINE_EDITOR
    return dangine::runGameWithEditor(game, squadfare::editorLayer(), dangine::EditorStart::Game, squadfare::gameRun(false), argc, argv);
#else
    return dangine::runGame(game, squadfare::gameRun(false), argc, argv);
#endif
}
