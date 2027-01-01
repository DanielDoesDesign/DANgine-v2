// Opt-in reflection (reflect.h): the registry and the value conversions.
#include <dangine/reflect.h>

#include <dangine/data_table.h>

#include <nlohmann/json.hpp>

#include <cctype>
#include <charconv>
#include <deque>
#include <format>
#include <utility>

namespace dangine {

namespace {

std::deque<TypeInfo>& types() {
    static std::deque<TypeInfo> t; // a deque: addresses stay put as types are added
    return t;
}

int components(FieldType t) {
    switch (t) {
    case FieldType::Vec2: return 2;
    case FieldType::Vec3: case FieldType::Colour3: return 3;
    case FieldType::Vec4: case FieldType::Colour4: return 4;
    default: return 1;
    }
}

bool parseFloat(std::string_view s, float& v) {
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
    if (!s.empty() && s.front() == '+') s.remove_prefix(1);
    if (s.empty()) return false;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    return ec == std::errc() && end == s.data() + s.size();
}

// The value a choice's name stands for (-1: no such name).
int choiceOf(const FieldInfo& f, std::string_view name) {
    for (std::size_t i = 0; i < f.choices.size(); ++i)
        if (f.choices[i] == name) return static_cast<int>(i);
    return -1;
}
// The name of the value it holds; null: a plain number, or none for that value.
const std::string* choiceName(const FieldInfo& f, const void* p) {
    const int v = *static_cast<const int*>(p);
    return v >= 0 && v < static_cast<int>(f.choices.size()) ? &f.choices[static_cast<std::size_t>(v)] : nullptr;
}

} // namespace

const FieldInfo* TypeInfo::field(std::string_view n) const {
    for (const FieldInfo& f : fields)
        if (f.name == n) return &f;
    return nullptr;
}

namespace reflect {

std::string snakeCase(std::string_view member) {
    std::string out;
    bool upper = false; // a run of capitals is one word: terminalXZ -> terminal_xz
    for (const char c : member) {
        const bool was = std::exchange(upper, std::isupper(static_cast<unsigned char>(c)) != 0);
        if (upper) {
            if (!out.empty() && !was) out += '_';
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        } else {
            out += c;
        }
    }
    return out;
}

std::string labelOf(std::string_view member) {
    std::string out = snakeCase(member);
    for (char& c : out) c = c == '_' ? ' ' : c;
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

const TypeInfo& add(TypeInfo info) {
    for (TypeInfo& t : types())
        if (t.name == info.name) return t = std::move(info); // registered again (tests): replaced
    return types().emplace_back(std::move(info));
}

} // namespace reflect

const TypeInfo* findType(std::string_view name) {
    for (const TypeInfo& t : types())
        if (t.name == name) return &t;
    return nullptr;
}

std::vector<const TypeInfo*> reflectedComponents() {
    std::vector<const TypeInfo*> out;
    for (const TypeInfo& t : types())
        if (t.component) out.push_back(&t);
    return out;
}

// A float as the double its shortest text reads back as (1.2f is 1.2, not 1.2000000476837158).
static double shortest(float v) { return std::stod(std::format("{}", v)); }

nlohmann::json fieldToJson(const FieldInfo& f, const void* obj) {
    void* p = f.at(const_cast<void*>(obj));
    switch (f.type) {
    case FieldType::Bool: return *static_cast<const bool*>(p);
    case FieldType::Int:
        if (const std::string* name = choiceName(f, p)) return *name;
        return *static_cast<const int*>(p);
    case FieldType::Float: return shortest(*static_cast<const float*>(p));
    case FieldType::String: return *static_cast<const std::string*>(p);
    default: {
        nlohmann::json a = nlohmann::json::array();
        const float* v = static_cast<const float*>(p);
        for (int i = 0; i < components(f.type); ++i) a.push_back(shortest(v[i]));
        return a;
    }
    }
}

int componentsFromJson(Registry& reg, EntityId e, const nlohmann::json& components) {
    if (!components.is_object()) return 0;
    int n = 0;
    for (const auto& [name, fields] : components.items()) {
        const TypeInfo* t = findType(name);
        if (!t || !t->component || !fields.is_object() || !t->has(reg, e)) continue;
        void* obj = t->get(reg, e);
        for (const auto& [field, value] : fields.items())
            if (const FieldInfo* f = t->field(field)) n += fieldFromJson(*f, obj, value);
    }
    return n;
}

bool fieldFromJson(const FieldInfo& f, void* obj, const nlohmann::json& value) {
    void* p = f.at(obj);
    switch (f.type) {
    case FieldType::Bool:
        if (!value.is_boolean() && !value.is_number()) return false;
        *static_cast<bool*>(p) = value.is_boolean() ? value.get<bool>() : value.get<double>() != 0.0;
        return true;
    case FieldType::Int:
        if (value.is_string()) {
            const int v = choiceOf(f, value.get<std::string>());
            if (v >= 0) *static_cast<int*>(p) = v;
            return v >= 0;
        }
        if (!value.is_number()) return false;
        *static_cast<int*>(p) = static_cast<int>(value.get<double>());
        return true;
    case FieldType::Float:
        if (!value.is_number()) return false;
        *static_cast<float*>(p) = value.get<float>();
        return true;
    case FieldType::String:
        if (!value.is_string()) return false;
        *static_cast<std::string*>(p) = value.get<std::string>();
        return true;
    default: {
        const int n = components(f.type);
        if (!value.is_array() || static_cast<int>(value.size()) != n) return false;
        for (const auto& c : value)
            if (!c.is_number()) return false;
        float* v = static_cast<float*>(p);
        for (int i = 0; i < n; ++i) v[i] = value[static_cast<std::size_t>(i)].get<float>();
        return true;
    }
    }
}

std::string fieldToText(const FieldInfo& f, const void* obj) {
    void* p = f.at(const_cast<void*>(obj));
    switch (f.type) {
    case FieldType::Bool: return *static_cast<const bool*>(p) ? "1" : "0";
    case FieldType::Int:
        if (const std::string* name = choiceName(f, p)) return *name;
        return std::to_string(*static_cast<const int*>(p));
    case FieldType::Float: return DataTable::formatFloat(*static_cast<const float*>(p));
    case FieldType::String: return *static_cast<const std::string*>(p);
    default: {
        std::string out;
        const float* v = static_cast<const float*>(p);
        for (int i = 0; i < components(f.type); ++i) out += (i ? ";" : "") + DataTable::formatFloat(v[i]);
        return out;
    }
    }
}

bool fieldFromText(const FieldInfo& f, void* obj, std::string_view text) {
    if (text.empty()) return true; // an empty cell: the default stays
    void* p = f.at(obj);
    switch (f.type) {
    case FieldType::String: *static_cast<std::string*>(p) = std::string(text); return true;
    case FieldType::Bool: {
        std::string l(text);
        for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (l == "1" || l == "true" || l == "yes" || l == "on") return *static_cast<bool*>(p) = true, true;
        if (l == "0" || l == "false" || l == "no" || l == "off") return *static_cast<bool*>(p) = false, true;
        return false;
    }
    case FieldType::Int: {
        if (const int named = choiceOf(f, text); named >= 0) return *static_cast<int*>(p) = named, true;
        float v = 0.0f;
        if (!parseFloat(text, v)) return false;
        *static_cast<int*>(p) = static_cast<int>(v);
        return true;
    }
    case FieldType::Float: return parseFloat(text, *static_cast<float*>(p));
    default: {
        const int n = components(f.type);
        float v[4] = {};
        int i = 0;
        std::size_t start = 0;
        while (i < n) {
            const std::size_t end = text.find(';', start);
            if (!parseFloat(text.substr(start, end == std::string_view::npos ? text.size() - start : end - start), v[i])) return false;
            ++i;
            if (end == std::string_view::npos) break;
            start = end + 1;
        }
        if (i != n) return false;
        float* out = static_cast<float*>(p);
        for (int k = 0; k < n; ++k) out[k] = v[k];
        return true;
    }
    }
}

int readRow(const TypeInfo& type, const DataTable& table, int row, void* obj) {
    if (row < 0 || row >= table.rowCount()) return 0;
    int set = 0;
    for (const FieldInfo& f : type.fields) {
        const int column = table.findColumn(f.name);
        if (column < 0) continue;
        const std::string& text = table.cell(row, column);
        if (!text.empty() && fieldFromText(f, obj, text)) ++set;
    }
    return set;
}

std::string describe(const TypeInfo& type, const void* obj) {
    std::string out;
    for (const FieldInfo& f : type.fields) out += std::format("{} = {}\n", f.name, fieldToText(f, obj));
    return out;
}

} // namespace dangine
