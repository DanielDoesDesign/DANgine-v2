#pragma once
// Quake-style command console. Commands write their output into a string so the
// same console serves the in-game UI, the command line and MCP.
#include <functional>
#include <map>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// Command registry plus the executor. The in-game view is engine/src/ui/console_view.cpp.
class Console {
public:
    // Tokens after the command name; the command appends its reply to `out`.
    using Args = std::vector<std::string>;
    using Command = std::function<void(const Args& args, std::string& out)>;

    // Registers `name` (help is shown by `help` and in the generated command doc). `where` records
    // whether the engine or the game registered it, for the command doc's sections.
    void addCommand(std::string_view name, std::string_view help, Command fn,
                    std::source_location where = std::source_location::current());
    // True when the command was registered by a file under engine/ (see fromEngineSource).
    bool commandFromEngine(std::string_view name) const;

    // Executes one or more ';'-separated commands. Unknown names fall back to cvars:
    // "r_width" prints the value, "r_width 160" sets it. Returns the combined output.
    std::string exec(std::string_view line);

    std::vector<std::pair<std::string, std::string>> commandList() const; // name, help
    // Removes a command (call before whatever it reaches goes away). Nothing if unknown.
    void removeCommand(std::string_view name);

    // Splits on whitespace, honouring "double quoted strings".
    static Args tokenize(std::string_view line);
    // The arguments without `flag` (e.g. "--json", anywhere after the name); `had` says whether it was
    // there. Commands that answer in JSON on request take it this way (docs/DEVTOOLS.md).
    static Args withoutFlag(const Args& args, std::string_view flag, bool& had);

    // Aliases (LimboConsole's): `name` runs `line`, with the words typed after the name appended.
    // A command of the same name wins.
    void addAlias(std::string_view name, std::string_view line);
    void removeAlias(std::string_view name);
    const std::map<std::string, std::string, std::less<>>& aliases() const { return aliases_; }

    // Runs a script: every line of the file (relative paths are from the executable's folder),
    // skipping blank lines and those starting with '#' or "//". False when it does not open.
    bool execFile(const std::string& path, std::string& out);

private:
    struct Entry {
        std::string help;
        Command fn;
        bool engine = false;
    };
    std::map<std::string, Entry, std::less<>> commands_;
    std::map<std::string, std::string, std::less<>> aliases_;
    int depth_ = 0; // aliases and scripts inside each other: a loop stops
};

// The global console.
Console& console(); // global console

// The console commands and watches (devtools.h) registered while a scope is current, so they can be
// taken away together: the scene machine opens one around each state's enter and undoes it when the
// state is left, so nothing registered by a freed state (capturing it or its scene) is left behind.
struct RegistrationScope {
    std::vector<std::string> commands, watches, statuses;
    void undo(); // removes them all, and forgets them
};
// The scope recording now (null: none); set and restored by its owner.
RegistrationScope*& currentRegistrationScope();

} // namespace dangine
