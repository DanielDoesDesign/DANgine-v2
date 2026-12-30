// The system's folder picker (folder_dialog.h), on SDL3's dialog.
#include <dangine/folder_dialog.h>

#include <dangine/log.h>

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_keyboard.h>

#include <algorithm>
#include <mutex>

namespace dangine {

namespace {

std::mutex gMutex;
bool gOpen = false;
std::optional<std::string> gChosen;

// SDL calls this from the dialog's thread: a null list on error, an empty one when cancelled.
void SDLCALL onChosen(void*, const char* const* files, int) {
    std::lock_guard lock(gMutex);
    gOpen = false;
    if (!files) {
        log::error("folder dialog: {}", SDL_GetError());
        return;
    }
    if (!files[0]) return; // cancelled
    std::string dir = files[0];
    std::replace(dir.begin(), dir.end(), '\\', '/');
    gChosen = std::move(dir);
}

} // namespace

bool openFolderDialog(const std::string& startDir) {
    {
        std::lock_guard lock(gMutex);
        if (gOpen) return false;
        gOpen = true;
    }
    SDL_ShowOpenFolderDialog(onChosen, nullptr, SDL_GetKeyboardFocus(), startDir.empty() ? nullptr : startDir.c_str(), false);
    return true;
}

std::optional<std::string> takeChosenFolder() {
    std::lock_guard lock(gMutex);
    std::optional<std::string> out = std::move(gChosen);
    gChosen.reset();
    return out;
}

} // namespace dangine
