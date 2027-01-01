#include <dangine/command_doc.h>

#include <dangine/console.h>
#include <dangine/cvar.h>

#include <algorithm>
#include <format>
#include <fstream>
#include <string_view>

namespace dangine {

namespace {

// The engine's half of the page: the console and the engine's own keys.
constexpr const char* kEngineIntro = R"(# DANgine: commands and settings

Generated from the running game: run `doc_commands docs/COMMANDS.md` in the console (from the repo
root, or give a full path) after adding or changing a command. Do not edit it by hand. The engine's
commands and settings come first, then the game's; a command belongs to whoever registered it.

## Opening the console
Press the backquote key (`` ` ``, under Esc) to drop the console down; press it again or **Esc**
to close it; the game pauses while it is open (`con_pause`). Type a command and press Enter. **Tab**
completes command, alias and setting names (and longer lines from the history), **Up/Down** walk
through what you typed before (kept between runs), **Ctrl+R** searches it. The list on the right
holds every command: click one to put it on the input line, hover it for its help. The level combo
and the filter above the lines narrow them; `log ...` sets what each output shows, `autoexec.cfg`
beside the game runs at start (docs/engine/log.md).

Commands also run over MCP (`console_exec`) and in test scripts (`{"exec": "..."}`).

# Engine

## Keys
| Key | Does |
|---|---|
| WASD, mouse | move, look (click the window to capture the mouse) |
| Space / Shift | jump / run |
| N | no clip (fly through walls; Space up, C down, Shift faster) |
| Tab | Quick Edit over the live level (in the studio: play); F5 in edit mode flies out of the body and back |
| F4 | the studio (the game stops or pauses under it) |
| `` ` `` | console |
| F1 | developer overlay (streaming, load times, watches); in edit mode, the editor's help |
| F11 or Alt+Enter | fullscreen |
| F2 | engine menu (debug builds); while an MCP client holds control, takes it back first |

The engine's own keys (F1, Tab, F4, F2: `bind_overlay`, `bind_edit`, `bind_studio`, `bind_engine_menu`) are
rebindable in F2 > Settings > Bindings (kept in engine_settings.json); the others are `bind_*` settings too.
)";

std::string cell(std::string s) { // a Markdown table cell
    std::string out;
    for (char c : s) {
        if (c == '|') out += "\\|"; // a pipe inside a table cell
        else if (c == '\n') out += ' ';
        else out += c;
    }
    return out;
}

void writeCommands(std::ofstream& f, bool engine) {
    f << "\n## Commands\n| Command | What it does |\n|---|---|\n";
    auto commands = console().commandList();
    std::sort(commands.begin(), commands.end());
    for (const auto& [name, help] : commands)
        if (console().commandFromEngine(name) == engine) f << std::format("| `{}` | {} |\n", name, cell(help));
}

void writeSettings(std::ofstream& f, bool engine) {
    f << "\n## Settings (cvars)\nChange with `set <name> <value>`, read with `get <name>`.\n\n"
         "| Name | Default | What it does |\n|---|---|---|\n";
    for (const CVar* v : cvars().list()) {
        if (v->flags & CVAR_READONLY) continue; // reported values, not settings
        if (v->engine != engine) continue;
        f << std::format("| `{}` | `{}` | {}{} |\n", v->name, v->defaultValue, cell(v->description),
                         v->flags & CVAR_LATCHED ? " (takes effect on restart)" : "");
    }
}

} // namespace

bool writeCommandDoc(const std::string& path, std::string_view intro) {
    std::ofstream f(path);
    if (!f) return false;
    f << kEngineIntro;
    writeCommands(f, true);
    writeSettings(f, true);
    f << "\n" << intro;
    writeCommands(f, false);
    writeSettings(f, false);
    return static_cast<bool>(f);
}

} // namespace dangine
