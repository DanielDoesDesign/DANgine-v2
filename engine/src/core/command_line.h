#pragma once
// The engine's command line: --fullscreen, --no-mcp, --script <file>, --script-exit, --hidden, +cvar value.
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dangine {

struct CommandLine {
    std::vector<std::pair<std::string, std::string>> deferredCvars; // "+cvar value" for cvars not yet known (a game's)
    std::string scriptPath;                                          // --script <file>
    bool scriptExit = false;                                         // --script-exit
    bool hidden = false;                                             // --hidden (tests: no window on screen)
    std::vector<std::string> named;                                  // every "+cvar" given (the saved engine settings leave them)

    bool scripted() const { return !scriptPath.empty(); }
    bool names(std::string_view cvar) const;
};

// Reads the arguments; a "+cvar value" for a cvar registered by now is set at once, the others wait in
// deferredCvars (setDeferredCvars, after the game registered its own).
CommandLine parseCommandLine(int argc, char** argv);
void setDeferredCvars(const CommandLine& cl);

} // namespace dangine
