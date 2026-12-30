#pragma once
// The system's folder picker (SDL3's dialog). It answers later, from its own thread: ask with
// openFolderDialog, then collect the answer with takeChosenFolder on later frames.
//   if (ImGui::Button("Add folder...")) openFolderDialog();
//   if (auto dir = takeChosenFolder()) addFolder(*dir);
// One question at a time: asking again while one is open does nothing.
#include <optional>
#include <string>

namespace dangine {

// Opens the picker, starting at startDir when given. False when one is already open.
bool openFolderDialog(const std::string& startDir = {});
// The folder picked since the last call ('/' separated), once; nothing while the picker is open, or
// when it was cancelled.
std::optional<std::string> takeChosenFolder();

} // namespace dangine
