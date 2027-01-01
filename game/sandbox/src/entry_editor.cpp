// The level editor: the game opened on a level (+ed_level name, default test_room) in edit mode,
// four panels and the cursor free. Tab plays from where the camera is; Tab again edits.
int runSandbox(int argc, char** argv, bool editor);

int main(int argc, char** argv) { return runSandbox(argc, argv, true); }
