#include "devtools/watch.h"

#include <dangine/console.h>

#include <nlohmann/json.hpp>

#include <map>

namespace dangine {
namespace {
struct Entry {
    std::function<double()> getter;
    std::string description;
};
std::map<std::string, Entry, std::less<>>& registry() {
    static std::map<std::string, Entry, std::less<>> r;
    return r;
}
} // namespace

void watch(std::string_view name, std::function<double()> getter, std::string_view description) {
    registry()[std::string(name)] = Entry{std::move(getter), std::string(description)};
    if (RegistrationScope* scope = currentRegistrationScope()) scope->watches.emplace_back(name); // console.h
}

namespace {
std::vector<std::pair<std::string, std::function<nlohmann::json()>>>& statusRegistry() {
    static std::vector<std::pair<std::string, std::function<nlohmann::json()>>> r;
    return r;
}
} // namespace

void addStatus(std::string_view section, std::function<nlohmann::json()> fn) {
    auto& r = statusRegistry();
    for (auto& [name, f] : r)
        if (name == section) return void(f = std::move(fn));
    r.emplace_back(std::string(section), std::move(fn));
    if (RegistrationScope* scope = currentRegistrationScope()) scope->statuses.emplace_back(section);
}

void removeStatus(std::string_view section) {
    std::erase_if(statusRegistry(), [&](const auto& p) { return p.first == section; });
}

void unwatch(std::string_view name) {
    if (auto it = registry().find(name); it != registry().end()) registry().erase(it);
}

std::optional<double> readWatch(std::string_view name) {
    const auto it = registry().find(name);
    if (it == registry().end() || !it->second.getter) return std::nullopt;
    return it->second.getter();
}

namespace watches {

nlohmann::json statusSections() {
    nlohmann::ordered_json out = nlohmann::ordered_json::object();
    for (const auto& [name, fn] : statusRegistry()) {
        try {
            out[name] = fn ? nlohmann::ordered_json(fn()) : nlohmann::ordered_json();
        } catch (const std::exception& e) {
            out[name] = std::string("error: ") + e.what();
        }
    }
    return out;
}

std::optional<double> read(std::string_view name) {
    auto it = registry().find(name);
    if (it == registry().end() || !it->second.getter) return std::nullopt;
    return it->second.getter();
}

std::vector<std::tuple<std::string, std::string, double>> list() {
    std::vector<std::tuple<std::string, std::string, double>> out;
    for (const auto& [name, entry] : registry()) {
        out.emplace_back(name, entry.description, entry.getter ? entry.getter() : 0.0);
    }
    return out;
}

} // namespace watches
} // namespace dangine

namespace dangine {
namespace {
std::vector<ToolSpec>& toolRegistry() {
    static std::vector<ToolSpec> tools;
    return tools;
}
} // namespace

void addTool(ToolSpec spec) {
    auto& tools = toolRegistry();
    for (ToolSpec& t : tools) {
        if (t.name == spec.name) {
            t = std::move(spec);
            return;
        }
    }
    tools.push_back(std::move(spec));
}

namespace gametools {
const ToolSpec* find(std::string_view name) {
    for (const ToolSpec& t : toolRegistry()) {
        if (t.name == name) return &t;
    }
    return nullptr;
}
const std::vector<ToolSpec>& all() { return toolRegistry(); }
} // namespace gametools
} // namespace dangine
