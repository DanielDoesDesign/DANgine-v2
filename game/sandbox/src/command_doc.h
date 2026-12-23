#pragma once
// Writes the command reference (docs/COMMANDS.md): keys, every console command with its help,
// and every cvar with its default, all read from the running game so it never goes stale.
#include <string>

bool writeCommandDoc(const std::string& path);
