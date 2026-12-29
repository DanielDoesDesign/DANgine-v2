// The engine's command line (command_line.h).
#include "core/command_line.h"

#include <dangine/cvar.h>
#include <dangine/log.h>

#include <algorithm>

namespace dangine {

bool CommandLine::names(std::string_view cvar) const { return std::ranges::find(named, cvar) != named.end(); }

CommandLine parseCommandLine(int argc, char** argv) {
    CommandLine cl;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--fullscreen") {
            cvars().set("r_fullscreen", "1");
        } else if (arg == "--no-mcp") {
            cvars().set("mcp_enable", "0");
        } else if (arg == "--script" && i + 1 < argc) {
            cl.scriptPath = argv[++i];
        } else if (arg == "--script-exit") {
            cl.scriptExit = true;
        } else if (arg == "--hidden") {
            cl.hidden = true;
        } else if (arg.size() > 1 && arg[0] == '+' && i + 1 < argc) {
            std::string name = arg.substr(1);
            std::string value = argv[++i];
            cl.named.push_back(name);
            if (cvars().set(name, value) == CVarRegistry::SetResult::Unknown) cl.deferredCvars.emplace_back(std::move(name), std::move(value));
        } else {
            log::warn("ignoring unknown argument: {}", arg);
        }
    }
    return cl;
}

void setDeferredCvars(const CommandLine& cl) {
    for (const auto& [name, value] : cl.deferredCvars)
        if (cvars().set(name, value) == CVarRegistry::SetResult::Unknown) log::warn("unknown cvar on command line: +{}", name);
}

} // namespace dangine
