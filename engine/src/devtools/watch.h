#pragma once
// Internal access to the game-facing devtools registries (watches, game tools).
#include <dangine/devtools.h>

#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace dangine::watches {
std::optional<double> read(std::string_view name);
std::vector<std::tuple<std::string, std::string, double>> list(); // name, description, value
// Every status section (addStatus), in the order added: {"engine": {...}, "scene": {...}, ...}.
nlohmann::json statusSections();
} // namespace dangine::watches

namespace dangine::gametools {
const ToolSpec* find(std::string_view name);
const std::vector<ToolSpec>& all();
} // namespace dangine::gametools
