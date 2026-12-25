#include <dangine/command_doc.h>

#include <dangine/console.h>
#include <dangine/cvar.h>

#include <algorithm>
#include <format>
#include <fstream>
#include <string_view>

namespace dangine {

namespace {

std::string cell(std::string s) { // a Markdown table cell
    std::string out;
    for (char c : s) {
        if (c == '|') out += "\\|"; // a pipe inside a table cell
        else if (c == '\n') out += ' ';
        else out += c;
    }
    return out;
}


} // namespace

bool writeCommandDoc(const std::string& path, std::string_view intro) {
    std::ofstream f(path);
    if (!f) return false;
    f << intro << "\n## Commands\n| Command | What it does |\n|---|---|\n";
    auto commands = console().commandList();
    std::sort(commands.begin(), commands.end());
    for (const auto& [name, help] : commands) f << std::format("| `{}` | {} |\n", name, cell(help));
    f << "\n## Settings (cvars)\nChange with `set <name> <value>`, read with `get <name>`.\n\n"
         "| Name | Default | What it does |\n|---|---|---|\n";
    for (const CVar* v : cvars().list()) {
        if (v->flags & CVAR_READONLY) continue; // reported values, not settings
        f << std::format("| `{}` | `{}` | {}{} |\n", v->name, v->defaultValue, cell(v->description),
                         v->flags & CVAR_LATCHED ? " (takes effect on restart)" : "");
    }
    return static_cast<bool>(f);
}

} // namespace dangine
