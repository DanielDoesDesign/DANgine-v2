// ImGui controls for reflected fields (reflect_widgets.h).
#include <dangine/editor/reflect_widgets.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>

#include <string>

namespace dangine {

bool fieldWidget(const FieldInfo& f, void* obj, bool marked) {
    void* p = f.at(obj);
    const bool ranged = f.max > f.min;
    const float speed = ranged ? (f.max - f.min) / 300.0f : 0.01f;
    if (marked) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram));
    const char* label = f.label.c_str();
    bool changed = false;
    switch (f.type) {
    case FieldType::Bool: changed = ImGui::Checkbox(label, static_cast<bool*>(p)); break;
    case FieldType::Int:
        changed = ImGui::DragInt(label, static_cast<int*>(p), ranged ? std::max(0.05f, speed) : 0.2f, static_cast<int>(f.min), static_cast<int>(f.max));
        break;
    case FieldType::Float: changed = ImGui::DragFloat(label, static_cast<float*>(p), speed, f.min, f.max, "%.3g"); break;
    case FieldType::Vec2: changed = ImGui::DragFloat2(label, static_cast<float*>(p), speed, f.min, f.max, "%.3g"); break;
    case FieldType::Vec3: changed = ImGui::DragFloat3(label, static_cast<float*>(p), speed, f.min, f.max, "%.3g"); break;
    case FieldType::Vec4: changed = ImGui::DragFloat4(label, static_cast<float*>(p), speed, f.min, f.max, "%.3g"); break;
    case FieldType::Colour3: changed = ImGui::ColorEdit3(label, static_cast<float*>(p), ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR); break;
    case FieldType::Colour4: changed = ImGui::ColorEdit4(label, static_cast<float*>(p), ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR); break;
    case FieldType::String: changed = ImGui::InputText(label, static_cast<std::string*>(p)); break;
    }
    if (marked) ImGui::PopStyleColor();
    ImGui::SetItemTooltip("%s%s", f.name.c_str(), marked ? "  (tweaked)" : "");
    return changed;
}

bool typeWidgets(const TypeInfo& type, void* obj, const FieldInfo** changed) {
    bool any = false;
    ImGui::PushID(type.name.c_str());
    for (const FieldInfo& f : type.fields) {
        ImGui::PushID(f.name.c_str());
        if (fieldWidget(f, obj)) {
            any = true;
            if (changed) *changed = &f;
        }
        ImGui::PopID();
    }
    ImGui::PopID();
    return any;
}

} // namespace dangine
