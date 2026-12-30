// The editor's state machine: Select, Place, Mode (editor.h says what each is). Every change of state
// goes through here, so a state's set-up and tidy-up happen in one place: the Place panels ask for
// Place, a game's switch asks for its Mode, Escape and a placement go back to Select.
//
//   Select --click in a Place panel--> Place --a click in the view places / Esc--------> Select
//   Select --drag out of a Place panel-> Drag --let go: over the view places, else drops-> Select
//   Select --a mode's switch--------> Mode  --its switch / Esc / another state---------> Select
//
// tool_ (the legacy tool table, legacy/tools_panel.cpp) follows: Select and Mode are its Select,
// Place and Drag its Place.
#include <dangine/editor/editor.h>

#include <imgui.h>

#include <algorithm>
#include <format>

namespace dangine {

const EditorHooks::Mode* Editor::currentMode() const {
    if (state_ != EditState::Mode) return nullptr;
    for (const EditorHooks::Mode& m : hooks_.modes)
        if (m.id == modeId_) return &m;
    return nullptr;
}

void Editor::toSelect() {
    if (const EditorHooks::Mode* m = currentMode(); m && m->exit) m->exit();
    if (placing()) selected_ = -1; // placing leaves nothing selected
    state_ = EditState::Select;
    modeId_.clear();
    tool_ = Tool::Select;
}

void Editor::toPlace(int prefab, bool drag) {
    toSelect(); // out of a mode first
    prefab_ = prefab;
    state_ = drag ? EditState::Drag : EditState::Place;
    tool_ = Tool::Place;
    status_ = drag ? std::format("Place {}: let go in the view (Esc: cancel)", prefabName())
                   : std::format("Place {}: click in the view (Esc: cancel)", prefabName());
}

bool Editor::toPlace(std::string_view prefab) {
    const auto& names = scene_->prefabs.list();
    const auto it = std::find(names.begin(), names.end(), prefab);
    if (it == names.end()) return false;
    toPlace(static_cast<int>(it - names.begin()), false);
    return true;
}

bool Editor::toMode(std::string_view id) {
    const auto it = std::find_if(hooks_.modes.begin(), hooks_.modes.end(), [id](const EditorHooks::Mode& m) { return m.id == id; });
    if (it == hooks_.modes.end()) return false;
    toSelect();
    state_ = EditState::Mode;
    modeId_ = it->id;
    tool_ = Tool::Select;
    selected_ = -1; // the gizmo out of the way
    if (it->enter) it->enter();
    status_ = std::format("{}: on (Esc: off)", it->label);
    return true;
}

bool Editor::cancelState() {
    if (state_ == EditState::Select) return false;
    status_ = placing() ? "Placing cancelled" : std::format("{}: off", modeId_);
    toSelect();
    return true;
}

std::string Editor::cursorText() const {
    static const char* kStates[] = {"Select", "Place", "Drag", "Mode"};
    std::string out = std::format("state {}{}  ghost {}  target {}x{}\n", kStates[static_cast<int>(state_)], modeId_.empty() ? "" : " " + modeId_,
                                  ghostDrawn_, target_.x, target_.y);
    if (placing())
        if (const auto w = ghostWhat_.find(prefabName()); w != ghostWhat_.end()) out += std::format("ghost of {}: {}\n", prefabName(), w->second);
    if (!cursorRay_) return out + "no cursor ray (the cursor is not over the 3D view)\n";
    out += std::format("ray from {:.2f} {:.2f} {:.2f} along {:.3f} {:.3f} {:.3f}\n", cursorO_.x, cursorO_.y, cursorO_.z, cursorD_.x, cursorD_.y, cursorD_.z);
    if (!cursorHit_) return out + "hits nothing\n";
    return out + std::format("hits {} at {:.2f} {:.2f} {:.2f}\n", cursorHit_->wall ? "a wall" : "a floor", cursorHit_->point.x, cursorHit_->point.y, cursorHit_->point.z);
}

void Editor::endPlaceDrag() {
    if (state_ != EditState::Drag || ImGui::IsMouseDown(ImGuiMouseButton_Left)) return;
    if (const std::optional<glm::vec3> p = cursorRay_ ? ghostPoint() : std::nullopt) placeAtSpot(*p); // let go over the view
    if (state_ == EditState::Drag) toSelect(); // refused, or let go off the view
}

} // namespace dangine
