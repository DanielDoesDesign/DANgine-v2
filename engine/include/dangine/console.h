#pragma once
// Quake-style command console. Commands write their output into a string so the
// same console serves the in-game UI, the command line and MCP.
#include <functional>
#include <map>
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

    // Registers `name` (help is shown by `help` and in the generated command doc).
    void addCommand(std::string_view name, std::string_view help, Command fn);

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
    };
    std::map<std::string, Entry, std::less<>> commands_;
};

// The global console.
Console& console(); // global console

} // namespace dangine
