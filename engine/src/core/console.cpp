#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/files.h>

#include <filesystem>
#include <format>
#include <fstream>

namespace dangine {

void Console::addCommand(std::string_view name, std::string_view help, Command fn, std::source_location where) {
    commands_[std::string(name)] = Entry{std::string(help), std::move(fn), fromEngineSource(where.file_name())};
    if (RegistrationScope* scope = currentRegistrationScope()) scope->commands.emplace_back(name);
}

void Console::removeCommand(std::string_view name) {
    if (auto it = commands_.find(name); it != commands_.end()) commands_.erase(it);
}

RegistrationScope*& currentRegistrationScope() {
    static RegistrationScope* scope = nullptr;
    return scope;
}

void RegistrationScope::undo() {
    for (const std::string& name : commands) console().removeCommand(name);
    for (const std::string& name : watches) unwatch(name);
    for (const std::string& name : statuses) removeStatus(name);
    commands.clear();
    watches.clear();
    statuses.clear();
}

bool Console::commandFromEngine(std::string_view name) const {
    auto it = commands_.find(name);
    return it != commands_.end() && it->second.engine;
}

Console::Args Console::tokenize(std::string_view line) {
    Args args;
    std::string current;
    bool inQuotes = false;
    bool hasToken = false;
    for (char c : line) {
        if (c == '"') {
            inQuotes = !inQuotes;
            hasToken = true;
        } else if (!inQuotes && (c == ' ' || c == '\t' || c == '\r' || c == '\n')) {
            if (hasToken) {
                args.push_back(std::move(current));
                current.clear();
                hasToken = false;
            }
        } else {
            current += c;
            hasToken = true;
        }
    }
    if (hasToken) {
        args.push_back(std::move(current));
    }
    return args;
}

Console::Args Console::withoutFlag(const Args& args, std::string_view flag, bool& had) {
    had = false;
    Args out;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (i > 0 && args[i] == flag) had = true;
        else out.push_back(args[i]);
    }
    return out;
}

static std::vector<std::string_view> splitStatements(std::string_view line) {
    std::vector<std::string_view> parts;
    bool inQuotes = false;
    std::size_t start = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"') {
            inQuotes = !inQuotes;
        } else if (line[i] == ';' && !inQuotes) {
            parts.push_back(line.substr(start, i - start));
            start = i + 1;
        }
    }
    parts.push_back(line.substr(start));
    return parts;
}

std::string Console::exec(std::string_view line) {
    std::string out;
    for (std::string_view statement : splitStatements(line)) {
        Args args = tokenize(statement);
        if (args.empty()) {
            continue;
        }
        const std::string& name = args[0];
        if (auto it = commands_.find(name); it != commands_.end()) {
            try {
                it->second.fn(args, out);
            } catch (const std::exception& e) {
                out += std::format("{}: error: {}\n", name, e.what());
            }
            continue;
        }
        if (auto al = aliases_.find(name); al != aliases_.end()) {
            if (depth_ >= 8) {
                out += std::format("{}: aliases nest too deep\n", name);
                continue;
            }
            std::string expanded = al->second;
            for (std::size_t i = 1; i < args.size(); ++i) expanded += " \"" + args[i] + "\"";
            ++depth_;
            out += exec(expanded);
            --depth_;
            continue;
        }
        if (CVar* var = cvars().find(name)) {
            if (args.size() == 1) {
                out += std::format("{} = \"{}\" (default \"{}\") - {}\n", var->name, var->value,
                                   var->defaultValue, var->description);
            } else {
                auto result = cvars().set(name, args[1]);
                if (result == CVarRegistry::SetResult::ReadOnly) {
                    out += std::format("{} is read-only\n", name);
                } else {
                    out += std::format("{} = \"{}\"{}\n", name, var->value,
                                       (var->flags & CVAR_LATCHED) ? " (takes effect on restart)" : "");
                }
            }
            continue;
        }
        out += std::format("unknown command or cvar: {}\n", name);
    }
    return out;
}

void Console::addAlias(std::string_view name, std::string_view line) { aliases_.insert_or_assign(std::string(name), std::string(line)); }

void Console::removeAlias(std::string_view name) {
    if (auto it = aliases_.find(name); it != aliases_.end()) aliases_.erase(it);
}

bool Console::execFile(const std::string& path, std::string& out) {
    std::filesystem::path p(path);
    if (!p.is_absolute()) p = std::filesystem::path(executableDir()) / p;
    std::ifstream in(p);
    if (!in) return false;
    if (depth_ >= 8) return out += std::format("{}: scripts nest too deep\n", path), true;
    ++depth_;
    for (std::string line; std::getline(in, line);) {
        const std::size_t first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || line[first] == '#' || line.compare(first, 2, "//") == 0) continue;
        out += exec(line);
    }
    --depth_;
    return true;
}

std::vector<std::pair<std::string, std::string>> Console::commandList() const {
    std::vector<std::pair<std::string, std::string>> list;
    for (const auto& [name, entry] : commands_) {
        list.emplace_back(name, entry.help);
    }
    return list;
}

Console& console() {
    static Console instance;
    return instance;
}

} // namespace dangine
