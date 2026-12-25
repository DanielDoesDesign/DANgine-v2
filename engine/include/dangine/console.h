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

    // Splits on whitespace, honouring "double quoted strings".
    static Args tokenize(std::string_view line);

private:
    struct Entry {
        std::string help;
        Command fn;
        bool engine = false;
    };
    std::map<std::string, Entry, std::less<>> commands_;
};

// The global console.
Console& console(); // global console

} // namespace dangine
