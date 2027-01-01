#include "type_docs_ui.h"

#include "entity_tab_ui.h"

#include <imgui.h>

#include <format>
#include <utility>

namespace dangine::entitytab {

namespace {

constexpr int kDeepest = 5; // types inside types: a type that holds itself (a tree) would never end

// A word of a type and what it is.
constexpr std::pair<const char*, const char*> kTypes[] = {
    {"bool", "true or false"},
    {"int", "a whole number"},
    {"unsigned", "a whole number, never below 0"},
    {"float", "a number with a decimal part"},
    {"double", "a number with a decimal part, more exact than a float"},
    {"char", "one letter of text"},
    {"size_t", "a whole number, never below 0: a size or a count"},
    {"int8_t", "a small whole number: -128 to 127"},
    {"int16_t", "a whole number: -32768 to 32767"},
    {"int32_t", "a whole number"},
    {"int64_t", "a very large whole number"},
    {"uint8_t", "a small whole number: 0 to 255"},
    {"uint16_t", "a whole number: 0 to 65535"},
    {"uint32_t", "a whole number, never below 0"},
    {"uint64_t", "a very large whole number, never below 0"},
    {"string", "text. Like a String in Godot"},
    {"string_view", "text that belongs to something else: read, not kept"},
    {"vec2", "two numbers (x, y). Like a Vector2 in Godot"},
    {"vec3", "three numbers: a place, a direction or a size (x, y, z), or a colour (red, green, blue). Like a Vector3 in Godot"},
    {"vec4", "four numbers, often a colour with its opacity. Like a Vector4 or a Color in Godot"},
    {"ivec2", "two whole numbers (x, y), such as a grid cell. Like a Vector2i in Godot"},
    {"ivec3", "three whole numbers (x, y, z). Like a Vector3i in Godot"},
    {"mat3", "a turn and a size, as a grid of 3 by 3 numbers. Like a Basis in Godot"},
    {"mat4", "a place, turn and size together, as a grid of 4 by 4 numbers. Like a Transform3D in Godot"},
    {"quat", "a turn in 3D. Like a Quaternion in Godot"},
    {"vector", "a list that can grow and shrink. Like an Array in Godot"},
    {"array", "a list of a fixed length"},
    {"deque", "a list that is quick to add to and take from at both ends"},
    {"map", "finds a value by its key, in the keys' order. Like a Dictionary in Godot"},
    {"unordered_map", "finds a value by its key. Like a Dictionary in Godot"},
    {"set", "a collection in which each value is there once"},
    {"unordered_set", "a collection in which each value is there once"},
    {"pair", "two values together"},
    {"optional", "a value that may be missing. Like a variable that can be null in Godot"},
    {"variant", "one value that can be any of these types"},
    {"function", "a piece of code to call later. Like a Callable in Godot"},
    {"unique_ptr", "owns another object: it goes when this goes"},
    {"shared_ptr", "shares another object, which goes when the last one holding it goes"},
    {"weak_ptr", "points at a shared object without keeping it"},
    {"json", "data as it is in a .json file"},
    {"EntityId", "another entity, by its number (0 none). Like a reference to a Node in Godot"},
    {"const", "it is read here, not changed"},
    {"mutable", "it may change even where the rest is only read"},
};

std::string typeTip(const TypeField& f, const std::map<std::string, TypeDoc>& types) {
    std::string tip = f.type + "\n\n" + explainType(f.type);
    for (const std::string& key : f.types) {
        const auto it = types.find(key);
        if (it == types.end()) continue;
        const TypeDoc& t = it->second;
        tip += std::format("\n{}: {}\n{}:{}\n{}{}", t.name,
                           t.kind == "enum" ? "one choice from a list (an enum, as in Godot)" : t.kind == "alias" ? "another name for a type" : "a group of fields of its own (a struct)",
                           t.file, t.line, t.comment.empty() ? "" : t.comment + "\n", t.code);
    }
    return tip;
}

void fieldRows(const TypeDoc& type, const std::map<std::string, TypeDoc>& types, int depth);

void fieldRow(const TypeField& f, const std::map<std::string, TypeDoc>& types, int depth) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    const bool opens = !f.types.empty() && depth < kDeepest;
    const ImGuiTreeNodeFlags leaf = ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_Bullet;
    const bool open = ImGui::TreeNodeEx(f.name.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth | (opens ? 0 : leaf)) && opens;
    tooltip(f.name + (f.note.empty() ? "" : "\n\n" + f.note) + (opens ? "\n\nOpen it to see what its type is made of." : ""));
    ImGui::TableNextColumn();
    if (!f.type.empty()) {
        ImGui::TextColored(ImVec4(0.45f, 0.75f, 0.9f, 1.0f), "%s", f.type.c_str());
        tooltip(typeTip(f, types));
    }
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(f.start.c_str());
    if (!f.start.empty()) tooltip(f.start);
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s", f.note.c_str());
    if (!open) return;
    for (const std::string& key : f.types) {
        const auto it = types.find(key);
        if (it == types.end()) continue;
        const TypeDoc& t = it->second;
        ImGui::PushID(key.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", t.name.c_str());
        tooltip(std::format("{}\n{}:{}\n\n{}", t.full, t.file, t.line, t.comment));
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", t.kind.c_str());
        ImGui::TableNextColumn();
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", t.kind == "alias" ? source::trimmed(t.code).c_str() : t.comment.c_str());
        fieldRows(t, types, depth + 1);
        ImGui::PopID();
    }
    ImGui::TreePop();
}

void fieldRows(const TypeDoc& type, const std::map<std::string, TypeDoc>& types, int depth) {
    for (const TypeField& f : type.fields) fieldRow(f, types, depth);
}

} // namespace

std::string explainType(const std::string& type) {
    std::string out;
    for (std::size_t i = 0; i < type.size();) {
        if (!source::isWord(type[i])) {
            if (type[i] == '*') out += "*: points at an object kept somewhere else, or at nothing (null)\n";
            if (type[i] == '[') out += "[ ]: a list of a fixed length\n";
            ++i;
            continue;
        }
        std::size_t end = i;
        while (end < type.size() && source::isWord(type[end])) ++end;
        const std::string word = type.substr(i, end - i);
        for (const auto& [name, text] : kTypes)
            if (word == name && out.find(word + ": ") == std::string::npos) out += word + ": " + text + "\n";
        i = end;
    }
    return out;
}

void typeFieldsTable(const TypeDoc& type, const std::map<std::string, TypeDoc>& types) {
    if (type.fields.empty()) return ImGui::TextDisabled("No fields: a marker. Having it or not is all it says");
    if (!ImGui::BeginTable("##fields", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp)) return;
    ImGui::TableSetupColumn("Name", 0, 1.3f);
    ImGui::TableSetupColumn("Type", 0, 1.2f);
    ImGui::TableSetupColumn("Starts at", 0, 0.8f);
    ImGui::TableSetupColumn("Notes", 0, 2.0f);
    ImGui::TableHeadersRow();
    fieldRows(type, types, 0);
    ImGui::EndTable();
}

std::string describeFields(const TypeDoc& type, const std::map<std::string, TypeDoc>& types, int depth) {
    std::string out;
    for (const TypeField& f : type.fields) {
        out += std::format("{:{}}{}{}{}{}\n", "", depth * 2, f.name, f.type.empty() ? "" : ": " + f.type, f.start.empty() ? "" : " = " + f.start, f.note.empty() ? "" : "  // " + f.note);
        if (depth > kDeepest) continue;
        for (const std::string& key : f.types)
            if (const auto it = types.find(key); it != types.end()) {
                out += std::format("{:{}}[{} {}]\n", "", depth * 2 + 2, it->second.kind, it->second.full);
                out += describeFields(it->second, types, depth + 2);
            }
    }
    return out;
}

} // namespace dangine::entitytab
