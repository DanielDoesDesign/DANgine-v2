#include <dangine/cvar.h>

#include <charconv>

namespace dangine {

int CVar::asInt() const {
    int v = 0;
    const char* b = value.data();
    auto [ptr, ec] = std::from_chars(b, b + value.size(), v);
    if (ec != std::errc{}) {
        return static_cast<int>(asFloat());
    }
    return v;
}

float CVar::asFloat() const {
    float v = 0.0f;
    const char* b = value.data();
    std::from_chars(b, b + value.size(), v);
    return v;
}

bool CVar::asBool() const {
    return value == "1" || value == "true" || value == "on" || value == "yes";
}

bool fromEngineSource(std::string_view file) {
    std::string path(file);
    for (char& c : path)
        if (c == '\\') c = '/';
    return path.find("/engine/") != std::string::npos;
}

CVar* CVarRegistry::add(std::string_view name, std::string_view defaultValue, std::string_view description,
                        std::uint32_t flags, std::source_location where) {
    if (CVar* existing = find(name)) {
        return existing;
    }
    auto var = std::make_unique<CVar>();
    var->name = name;
    var->value = defaultValue;
    var->defaultValue = defaultValue;
    var->description = description;
    var->flags = flags;
    var->engine = fromEngineSource(where.file_name());
    CVar* raw = var.get();
    vars_.emplace(std::string(name), std::move(var));
    return raw;
}

CVar* CVarRegistry::find(std::string_view name) {
    auto it = vars_.find(name);
    return it == vars_.end() ? nullptr : it->second.get();
}

const CVar* CVarRegistry::find(std::string_view name) const {
    auto it = vars_.find(name);
    return it == vars_.end() ? nullptr : it->second.get();
}

CVarRegistry::SetResult CVarRegistry::set(std::string_view name, std::string_view value, bool force) {
    CVar* var = find(name);
    if (!var) {
        return SetResult::Unknown;
    }
    if ((var->flags & CVAR_READONLY) && !force) {
        return SetResult::ReadOnly;
    }
    if (var->value != value) {
        var->value = value;
        ++var->modificationCount;
    }
    return SetResult::Ok;
}

std::vector<const CVar*> CVarRegistry::list() const {
    std::vector<const CVar*> out;
    out.reserve(vars_.size());
    for (const auto& [name, var] : vars_) {
        out.push_back(var.get());
    }
    return out;
}

CVarRegistry& cvars() {
    static CVarRegistry registry;
    return registry;
}

} // namespace dangine
