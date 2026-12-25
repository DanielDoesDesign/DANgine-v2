#pragma once
// Writes the command reference (docs/COMMANDS.md): keys, every console command with its help,
// and every cvar with its default, all read from the running game so it never goes stale.
// `intro` (Markdown) comes first: the game's keys and notes.
#include <string>
#include <string_view>

namespace dangine {

bool writeCommandDoc(const std::string& path, std::string_view intro);

} // namespace dangine
