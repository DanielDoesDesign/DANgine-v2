// The scale field with its lock (scale_field.h).
#include <dangine/editor/scale_field.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace dangine {

bool scaleField(const char* label, glm::vec3& scale, float speed, float lo, float hi, const char* format) {
    ImGui::PushID(label);
    ImGuiStorage* store = ImGui::GetStateStorage();
    const ImGuiID lockId = ImGui::GetID("##lock");
    bool locked = store->GetBool(lockId, true);

    // The toggle first, a small square, lit while locked.
    if (locked) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    const float side = ImGui::GetFrameHeight();
    if (ImGui::Button(locked ? "=##lock" : "-##lock", ImVec2(side, side))) store->SetBool(lockId, locked = !locked);
    if (locked) ImGui::PopStyleColor();
    ImGui::SetItemTooltip(locked ? "Uniform scale: X, Y and Z change together (click to free them)"
                                 : "Free scale: each axis on its own (click to lock them together)");
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);

    const glm::vec3 was = scale;
    ImGui::SetNextItemWidth(ImGui::CalcItemWidth() - side - ImGui::GetStyle().ItemInnerSpacing.x);
    // The drag is the last item, so callers' IsItemActivated / tooltips see it.
    bool changed = ImGui::DragFloat3(label, &scale.x, speed, lo, hi, format);
    ImGui::PopID();
    if (!changed || !locked) return changed;
    // The axis that moved sets the factor for all three; from 0 there is no factor, so all take its value.
    for (int a = 0; a < 3; ++a) {
        if (scale[a] == was[a]) continue;
        if (std::abs(was[a]) < 1e-6f) scale = glm::vec3(scale[a]);
        else scale = was * (scale[a] / was[a]);
        break;
    }
    for (int a = 0; a < 3; ++a) scale[a] = std::clamp(scale[a], lo, hi);
    return true;
}

} // namespace dangine
