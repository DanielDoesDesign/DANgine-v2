// The Mockup tab's panels and commands (mockup.h): the design and its parts at the left, the picked
// part at the right. The view is mockup_view.cpp.
#include "mockup_state.h"

#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/asset_pickers.h>
#include <dangine/editor/mockup.h>
#include <dangine/editor/scale_field.h>
#include <dangine/files.h>
#include <dangine/look_references.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>

namespace dangine {

namespace mockup {

State& st() {
    static State s;
    return s;
}

design::Part* selectedPart() {
    State& s = st();
    return s.selected >= 0 && s.selected < static_cast<int>(s.doc.parts.size()) ? &s.doc.parts[static_cast<std::size_t>(s.selected)] : nullptr;
}

void addPart(design::Shape shape) {
    State& s = st();
    design::Part p;
    p.shape = shape;
    p.name = design::kShapeNames[static_cast<int>(shape)];
    // Stands on the grid at the view's target.
    const float halfHeight = shape == design::Shape::Model ? 0.0f // a model stands on its lowest point
                             : shape == design::Shape::Box || shape == design::Shape::Prism ? p.size.y * 0.5f : p.height * 0.5f;
    p.position = {s.bench.view.target.x, halfHeight, s.bench.view.target.z};
    if (s.bench.snap > 0.0f) p.position.x = std::round(p.position.x / s.bench.snap) * s.bench.snap, p.position.z = std::round(p.position.z / s.bench.snap) * s.bench.snap;
    if (shape == design::Shape::Model) p.colour = glm::vec3(1.0f); // its own colours
    else if (const design::Part* from = selectedPart(); from && from->shape != design::Shape::Model) p.colour = from->colour; // keeps painting in the picked colour
    s.doc.parts.push_back(std::move(p));
    s.selected = static_cast<int>(s.doc.parts.size()) - 1;
    changed();
}

void duplicateSelected() {
    State& s = st();
    const design::Part* p = selectedPart();
    if (!p) return;
    design::Part copy = *p;
    copy.position.x += s.bench.snap > 0.0f ? s.bench.snap * 4.0f : 1.0f; // beside it, so it shows
    s.doc.parts.insert(s.doc.parts.begin() + s.selected + 1, std::move(copy));
    ++s.selected;
    changed();
}

void removeSelected() {
    State& s = st();
    if (!selectedPart()) return;
    s.doc.parts.erase(s.doc.parts.begin() + s.selected);
    s.selected = std::min(s.selected, static_cast<int>(s.doc.parts.size()) - 1);
    changed();
}

std::string meshKey(const design::Part& p) {
    using design::Shape;
    std::string k = std::format("{}{}", static_cast<int>(p.shape), p.faceted ? "f" : "");
    switch (p.shape) {
    case Shape::Box: k += std::format(" {} {} {}", p.size.x, p.size.y, p.size.z); break;
    case Shape::Prism: k += std::format(" {} {} {} {}", p.size.x, p.size.y, p.size.z, p.leftToRight); break;
    case Shape::Sphere: k += std::format(" {} {} {} {} {}", p.radius, p.height, p.segments, p.rings, p.hemisphere); break;
    case Shape::Capsule: k += std::format(" {} {} {} {}", p.radius, p.height, p.segments, p.rings); break;
    case Shape::Cylinder:
        k += std::format(" {} {} {} {}", p.top, p.bottom, p.height, p.segments);
        if (p.band) k += std::format(" band {} {}", p.middle, p.middleAt);
        break;
    case Shape::Model: k += " " + p.model; break;
    }
    return k;
}

} // namespace mockup

namespace {

using namespace mockup;
using design::Shape;

// New / Open over unsaved changes: the first click warns, the second discards.
bool discardOk() {
    State& s = st();
    if (!s.dirty || s.confirmDiscard) return s.confirmDiscard = false, true;
    s.confirmDiscard = true;
    s.message = "Unsaved changes: click again to discard them";
    return false;
}

void newDesign() {
    State& s = st();
    s.doc = {};
    s.savedAs.clear();
    s.selected = -1;
    s.dirty = false;
    s.message = "New design";
}

bool openDesign(const std::string& name) {
    State& s = st();
    design::Design d;
    std::string error;
    if (!design::load(name, d, &error)) return s.message = error, false;
    s.doc = std::move(d);
    s.savedAs = name;
    s.selected = s.doc.parts.empty() ? -1 : 0;
    s.dirty = false;
    s.message = "Opened " + name;
    return true;
}

// The quick load list: the saved designs with their kind, notes and part count, read again on a
// save, Refresh, or every few seconds while the panel shows.
struct Saved {
    std::string name, kind, notes;
    std::size_t parts = 0;
};
std::vector<Saved> g_saved;
double g_savedAt = -1.0; // ImGui time of the last read; < 0: read next time

void readSaved() {
    g_saved.clear();
    for (const std::string& n : design::list()) {
        design::Design d;
        Saved e{.name = n};
        if (design::load(n, d)) e.kind = d.kind, e.notes = d.notes, e.parts = d.parts.size();
        else e.kind = "unreadable";
        g_saved.push_back(std::move(e));
    }
    g_savedAt = ImGui::GetTime();
}

bool saveDesign(const std::string& name) {
    State& s = st();
    std::string error;
    g_savedAt = -1.0; // the list shows it
    if (!design::save(name, s.doc, &error)) return s.message = error, false;
    s.doc.name = name;
    s.savedAs = name;
    s.dirty = false;
    s.message = std::format("Saved designs/{}.json", name);
    return true;
}

// Edits that mark the design unsaved.
bool edited(bool b) {
    if (b) changed();
    return b;
}

void fileButtons() {
    State& s = st();
    static std::string saveName;
    if (ImGui::Button("New") && discardOk()) newDesign();
    ImGui::SameLine();
    if (ImGui::Button("Open...")) ImGui::OpenPopup("##mockup_open");
    if (ImGui::BeginPopup("##mockup_open")) {
        const std::vector<std::string> names = design::list();
        if (names.empty()) ImGui::TextDisabled("No designs in assets/designs/ yet");
        for (const std::string& n : names)
            if (ImGui::Selectable(n.c_str(), n == s.savedAs) && discardOk()) openDesign(n);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(s.savedAs.empty());
    if (ImGui::Button("Save")) saveDesign(s.savedAs);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Save as...")) saveName = s.savedAs, ImGui::OpenPopup("##mockup_saveas");
    if (ImGui::BeginPopup("##mockup_saveas")) {
        ImGui::TextUnformatted("assets/designs/<name>.json");
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputTextWithHint("##name", "name: a-z 0-9 _ -", &saveName, ImGuiInputTextFlags_EnterReturnsTrue);
        const bool ok = design::validName(saveName);
        if (!ok) ImGui::TextDisabled("Names use a-z, 0-9, _ and -");
        ImGui::BeginDisabled(!ok);
        if ((ImGui::Button("Save") || enter) && ok && saveDesign(saveName)) ImGui::CloseCurrentPopup();
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    ImGui::TextDisabled("%s%s", s.savedAs.empty() ? "(not saved)" : ("designs/" + s.savedAs + ".json").c_str(), s.dirty ? " *" : "");
    if (!s.message.empty()) ImGui::TextWrapped("%s", s.message.c_str());
}

const char* shapeLabel(const design::Part& p) {
    if (p.shape == Shape::Cylinder && (p.top <= 0.0f || p.bottom <= 0.0f)) return "cone";
    return design::kShapeNames[static_cast<int>(p.shape)];
}

void partsList() {
    State& s = st();
    ImGui::SeparatorText("Parts");
    ImGui::TextDisabled("Add:");
    const auto add = [](const char* label, Shape shape, bool cone = false) {
        ImGui::SameLine();
        if (!ImGui::SmallButton(label)) return;
        addPart(shape);
        if (cone) selectedPart()->top = 0.0f, selectedPart()->name = "cone";
    };
    add("Box", Shape::Box);
    add("Sphere", Shape::Sphere);
    add("Capsule", Shape::Capsule);
    add("Cylinder", Shape::Cylinder);
    add("Cone", Shape::Cylinder, true);
    add("Prism", Shape::Prism);
    ImGui::SameLine();
    if (ImGui::SmallButton("Model...")) ImGui::OpenPopup("##mockup_model");
    ImGui::SetItemTooltip("An existing model file (OBJ or .vox) from assets/models, to size against the rest");
    if (ImGui::BeginPopup("##mockup_model")) {
        if (const std::string path = pickModelFile(); !path.empty()) {
            addPart(Shape::Model);
            selectedPart()->model = path;
            selectedPart()->name = std::filesystem::path(path).stem().string();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::BeginDisabled(!selectedPart());
    if (ImGui::SmallButton("Duplicate")) duplicateSelected();
    ImGui::SameLine();
    if (ImGui::SmallButton("Delete")) removeSelected();
    ImGui::SameLine();
    if (ImGui::SmallButton("Up") && s.selected > 0) std::swap(s.doc.parts[s.selected], s.doc.parts[s.selected - 1]), --s.selected, changed();
    ImGui::SameLine();
    if (ImGui::SmallButton("Down") && s.selected + 1 < static_cast<int>(s.doc.parts.size()))
        std::swap(s.doc.parts[s.selected], s.doc.parts[s.selected + 1]), ++s.selected, changed();
    ImGui::EndDisabled();
    ImGui::BeginChild("##parts", ImVec2(0, 0), ImGuiChildFlags_Borders);
    for (int i = 0; i < static_cast<int>(s.doc.parts.size()); ++i) {
        design::Part& p = s.doc.parts[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        bool shown = !p.hidden;
        if (ImGui::Checkbox("##shown", &shown)) p.hidden = !shown, changed();
        ImGui::SetItemTooltip("Shown in the view (a hidden part stays in the file)");
        ImGui::SameLine();
        const ImVec4 c(p.colour.x, p.colour.y, p.colour.z, 1.0f);
        ImGui::ColorButton("##c", c, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker, ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()));
        ImGui::SameLine();
        if (ImGui::Selectable(std::format("{}  ({})", p.name, shapeLabel(p)).c_str(), i == s.selected)) s.selected = i;
        ImGui::PopID();
    }
    if (s.doc.parts.empty()) ImGui::TextDisabled("Add a shape above");
    ImGui::EndChild();
}

// A model part brought in from the game (References > Edit): where from, and Apply to game, which
// sends its size back through the reference's apply (look_references.h; a data table cell tweak).
void linkedModel(const design::Part& p, Scene* scene) {
    if (p.linkName.empty()) return;
    ImGui::PushStyleColor(ImGuiCol_Text, editorGameColour());
    ImGui::Text("From the game: %s / %s", p.linkFolder.c_str(), p.linkName.c_str());
    ImGui::PopStyleColor();
    const LookReference* l = findLookReference(p.linkFolder, p.linkName);
    const bool can = scene && l && l->apply;
    ImGui::BeginDisabled(!can);
    if (ImGui::Button("Apply to game")) {
        const LookApply apply = l->apply; // a copy: applying may register the game's references again
        std::string message;
        apply(*scene, LookEdit{.scale = p.scale}, message);
        st().message = message;
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip(can ? "Sends this scale to the game's data (as a tweak until baked): the reference in the row shows it"
                              : !scene ? "Load a level: the game takes the change"
                                       : "The game does not take changes to this one");
    if (!st().message.empty()) ImGui::TextWrapped("%s", st().message.c_str());
}

} // namespace

void mockupDesignPanel() {
    State& s = st();
    fileButtons();
    ImGui::SeparatorText("Design");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##kind", ("Kind: " + s.doc.kind).c_str())) {
        for (const char* k : design::kKinds)
            if (ImGui::Selectable(k, s.doc.kind == k)) s.doc.kind = k, changed();
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Notes: how it looks and behaves (saved in the file)");
    edited(ImGui::InputTextMultiline("##notes", &s.doc.notes, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 8.0f), ImGuiInputTextFlags_WordWrap));
    ImGui::SeparatorText("Grid");
    ImGui::SetNextItemWidth(-FLT_MIN);
    const std::string cells = std::format("{0} x {0} cells", s.doc.gridCells);
    edited(ImGui::SliderInt("##cells", &s.doc.gridCells, 1, 64, cells.c_str(), ImGuiSliderFlags_AlwaysClamp));
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5f);
    ImGui::DragFloat("snap (m)", &s.bench.snap, 0.01f, 0.0f, 5.0f, s.bench.snap > 0.0f ? "%.2f" : "free");
    ImGui::SetItemTooltip("The step a dragged part moves in; 0: free");
    partsList();
}

void mockupDesignsPanel() {
    State& s = st();
    static std::string filter;
    static std::string kind; // empty: every kind
    if (g_savedAt < 0.0 || ImGui::GetTime() - g_savedAt > 3.0) readSaved();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    ImGui::InputTextWithHint("##filter", "filter", &filter);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() * 2.6f);
    if (ImGui::BeginCombo("##kind", kind.empty() ? "all kinds" : kind.c_str())) {
        if (ImGui::Selectable("all kinds", kind.empty())) kind.clear();
        for (const char* k : design::kKinds)
            if (ImGui::Selectable(k, kind == k)) kind = k;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Refresh")) readSaved();
    if (s.confirmDiscard) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Unsaved changes: click again to discard them");
    ImGui::BeginChild("##designs", ImVec2(0, 0), ImGuiChildFlags_Borders);
    int shown = 0;
    for (const Saved& e : g_saved) {
        if (!kind.empty() && e.kind != kind) continue;
        if (!filter.empty() && e.name.find(filter) == std::string::npos && e.notes.find(filter) == std::string::npos) continue;
        ++shown;
        ImGui::PushID(e.name.c_str());
        if (ImGui::Selectable(std::format("{}##row", e.name).c_str(), e.name == s.savedAs) && e.name != s.savedAs && discardOk()) openDesign(e.name);
        if (ImGui::BeginItemTooltip()) {
            ImGui::Text("%s: %s, %zu parts", e.name.c_str(), e.kind.c_str(), e.parts);
            if (!e.notes.empty()) {
                ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24.0f);
                ImGui::TextUnformatted(e.notes.c_str());
                ImGui::PopTextWrapPos();
            }
            ImGui::EndTooltip();
        }
        ImGui::SameLine(ImGui::GetContentRegionAvail().x * 0.6f);
        ImGui::TextDisabled("%s, %zu", e.kind.c_str(), e.parts);
        ImGui::PopID();
    }
    if (g_saved.empty()) ImGui::TextDisabled("No designs in assets/designs/ yet: Save as... keeps one");
    else if (!shown) ImGui::TextDisabled("None match");
    ImGui::EndChild();
}

void mockupPartPanel(Scene* scene) {
    State& s = st();
    design::Part* p = selectedPart();
    if (!p) return ImGui::TextDisabled("Pick a part in the list or the view.");
    ImGui::PushItemWidth(-ImGui::GetFontSize() * 6.0f);
    edited(ImGui::InputText("name", &p->name));
    int shape = static_cast<int>(p->shape);
    if (ImGui::Combo("shape", &shape, design::kShapeNames, static_cast<int>(std::size(design::kShapeNames)))) p->shape = static_cast<Shape>(shape), changed();
    ImGui::SeparatorText("Shape");
    const float step = 0.01f;
    switch (p->shape) {
    case Shape::Box: edited(ImGui::DragFloat3("size", &p->size.x, step, 0.01f, 100.0f, "%.2f")); break;
    case Shape::Prism:
        edited(ImGui::DragFloat3("size", &p->size.x, step, 0.01f, 100.0f, "%.2f"));
        edited(ImGui::SliderFloat("top at", &p->leftToRight, 0.0f, 1.0f, "%.2f"));
        break;
    case Shape::Sphere:
        edited(ImGui::DragFloat("radius", &p->radius, step, 0.01f, 100.0f, "%.2f"));
        edited(ImGui::DragFloat("height", &p->height, step, 0.01f, 200.0f, "%.2f"));
        edited(ImGui::Checkbox("hemisphere", &p->hemisphere));
        edited(ImGui::SliderInt("segments", &p->segments, 3, 64));
        edited(ImGui::SliderInt("rings", &p->rings, 1, 32));
        break;
    case Shape::Capsule:
        edited(ImGui::DragFloat("radius", &p->radius, step, 0.01f, 100.0f, "%.2f"));
        edited(ImGui::DragFloat("height", &p->height, step, 0.01f, 200.0f, "%.2f"));
        edited(ImGui::SliderInt("segments", &p->segments, 3, 64));
        edited(ImGui::SliderInt("rings", &p->rings, 1, 32));
        break;
    case Shape::Cylinder:
        edited(ImGui::DragFloat("top radius", &p->top, step, 0.0f, 100.0f, "%.2f"));
        if (p->band) {
            edited(ImGui::DragFloat("middle radius", &p->middle, step, 0.0f, 100.0f, "%.2f"));
            edited(ImGui::SliderFloat("middle at", &p->middleAt, 0.0f, 1.0f, "%.2f"));
            ImGui::SetItemTooltip("The band's height: 0 the bottom, 0.5 halfway, 1 the top");
        }
        edited(ImGui::DragFloat("bottom radius", &p->bottom, step, 0.0f, 100.0f, "%.2f"));
        if (ImGui::Checkbox("middle band", &p->band)) {
            if (p->band) p->middle = std::max(p->top, p->bottom); // starts as wide as the wider end
            changed();
        }
        ImGui::SetItemTooltip("A band of its own radius part way up: pinch both ends and the middle stays wide (a diamond, a barrel)");
        edited(ImGui::DragFloat("height", &p->height, step, 0.01f, 200.0f, "%.2f"));
        edited(ImGui::SliderInt("segments", &p->segments, 3, 64));
        break;
    case Shape::Model:
        if (ImGui::Button("File...")) ImGui::OpenPopup("##part_model");
        ImGui::SameLine();
        ImGui::TextUnformatted(p->model.empty() ? "(none)" : p->model.c_str());
        if (ImGui::BeginPopup("##part_model")) {
            if (const std::string path = pickModelFile(); !path.empty()) p->model = path, changed(), ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        PartBox box;
        if (!p->model.empty() && !partBox(*p, box)) ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "Does not load (see the log)");
        else if (!p->model.empty()) {
            const glm::vec3 size = (box.hi - box.lo) * p->scale;
            ImGui::TextDisabled("%.3f x %.3f x %.3f m at this scale", size.x, size.y, size.z);
        }
        linkedModel(*p, scene);
        break;
    }
    if (p->shape != Shape::Model) {
        edited(ImGui::Checkbox("faceted", &p->faceted));
        ImGui::SetItemTooltip("Flat shading: each face its own, so low segments read as cut facets (a crystal)");
    }
    ImGui::SeparatorText("Transform");
    const float move = s.bench.snap > 0.0f ? s.bench.snap : step;
    edited(ImGui::DragFloat3("position", &p->position.x, move * 0.5f, -1000.0f, 1000.0f, "%.2f"));
    glm::vec3 rot(p->pitchDeg, p->yawDeg, p->rollDeg);
    if (edited(ImGui::DragFloat3("pitch yaw roll", &rot.x, 1.0f, -360.0f, 360.0f, "%.0f")))
        p->pitchDeg = rot.x, p->yawDeg = rot.y, p->rollDeg = rot.z;
    edited(scaleField("scale", p->scale, step));
    if (ImGui::SmallButton("Snap to grid") && s.bench.snap > 0.0f) {
        for (int i = 0; i < 3; ++i) p->position[i] = std::round(p->position[i] / s.bench.snap) * s.bench.snap;
        changed();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("On the ground")) { // its lowest point at y 0 (before rotation)
        const float half = p->shape == Shape::Box || p->shape == Shape::Prism ? p->size.y * 0.5f : p->height * 0.5f;
        p->position.y = (p->shape == Shape::Model || (p->shape == Shape::Sphere && p->hemisphere) ? 0.0f : half) * p->scale.y;
        changed();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset rotation")) p->pitchDeg = p->yawDeg = p->rollDeg = 0.0f, changed();
    ImGui::SeparatorText("Look");
    edited(ImGui::ColorEdit3(p->shape == Shape::Model ? "tint" : "colour", &p->colour.x));
    if (p->shape != Shape::Model) edited(ImGui::SliderFloat("opacity", &p->opacity, 0.0f, 1.0f, "%.2f"));
    bool shown = !p->hidden;
    if (ImGui::Checkbox("shown", &shown)) p->hidden = !shown, changed();
    ImGui::PopItemWidth();
}

namespace {

std::string describe() {
    State& s = st();
    const BenchView& v = s.bench.view;
    const Bench::Shown& sh = s.bench.shown();
    std::string out = std::format("design {} ({}), kind {}, {} parts{}\n", s.savedAs.empty() ? "(unsaved)" : s.savedAs, s.doc.name.empty() ? "-" : s.doc.name,
                                  s.doc.kind, s.doc.parts.size(), s.dirty ? ", unsaved changes" : "");
    out += std::format("grid {0} x {0} cells of 1 m; snap {1} m\n", s.doc.gridCells, s.bench.snap);
    out += std::format("view {}{}, yaw {:.2f}, pitch {:.1f}, ortho {:.2f} m, {} renders, target {} x {}\n", v.iso ? "iso" : "perspective",
                       v.iso && v.gamePixels ? " game pixels" : "", v.yaw, v.isoPitchDeg, v.orthoHeight, sh.renders, sh.targetSize.x, sh.targetSize.y);
    if (sh.pixels)
        out += std::format("pixels: frame {} x {}, shown {:.1f} x {:.1f} texels of {:.4f} m, error {:.2f} {:.2f}, {}, {}, {}\n", sh.pixelView.internal.x,
                           sh.pixelView.internal.y, sh.pixelView.shown.x, sh.pixelView.shown.y, sh.pixelView.texel, sh.pixelView.snap.texelError.x,
                           sh.pixelView.snap.texelError.y, sh.gameCamera ? "game pixel camera" : "defaults",
                           sh.upscale == Upscale::SmoothPixel ? "smooth pixel" : "nearest", sh.upscaled ? "upscaled" : "not upscaled");
    if (!s.doc.notes.empty()) out += "notes: " + s.doc.notes + "\n";
    for (int i = 0; i < static_cast<int>(s.doc.parts.size()); ++i) {
        const design::Part& p = s.doc.parts[static_cast<std::size_t>(i)];
        out += std::format("{}{} {} {} at {:.2f} {:.2f} {:.2f}, colour {:.2f} {:.2f} {:.2f}{}{}\n", i == s.selected ? "> " : "  ", i, p.name, shapeLabel(p),
                           p.position.x, p.position.y, p.position.z, p.colour.x, p.colour.y, p.colour.z, p.opacity < 1.0f ? std::format(", opacity {:.2f}", p.opacity) : "",
                           p.hidden ? ", hidden" : "");
    }
    for (std::size_t i = 0; i < s.doc.references.size(); ++i) {
        const design::Reference& r = s.doc.references[i];
        const State::RefSlot slot = i < s.refRow.size() ? s.refRow[i] : State::RefSlot{};
        out += std::format("  ref {} {} ({}{}): at x {:.2f}, {:.2f} x {:.2f} x {:.2f} m{}{}\n", r.source, r.name, r.folder.empty() ? "-" : r.folder,
                           r.yawDeg != 0.0f ? std::format(", yaw {:.0f}", r.yawDeg) : "", slot.at.x, slot.size.x, slot.size.y, slot.size.z,
                           slot.known ? "" : ", not in this game (a box)", r.hidden ? ", hidden" : "");
    }
    if (!s.message.empty()) out += "message: " + s.message + "\n";
    return out;
}

} // namespace

void registerMockupCommands() {
    watch("ed_mockup_parts", [] { return static_cast<double>(st().doc.parts.size()); }, "editor: the Mockup tab's design: its parts");
    console().addCommand(
        "ed_mockup",
        "ed_mockup [new | open <name> | save [name] | list | add <box|sphere|capsule|cylinder|cone|prism> | select <i> | delete | dup | iso 0|1 | pixels 0|1 | grid <cells> | kind <kind> | notes <text> | ref <prefab|look> <name> [folder] | refclear]: the studio's Mockup tab (designs from primitives); describes it",
        [](const Console::Args& a, std::string& out) {
            State& s = st();
            const std::string cmd = a.size() > 1 ? a[1] : "";
            const std::string arg = a.size() > 2 ? a[2] : "";
            if (cmd == "new") s.dirty = false, newDesign();
            else if (cmd == "open" && !arg.empty()) openDesign(arg);
            else if (cmd == "save") saveDesign(arg.empty() ? s.savedAs : arg);
            else if (cmd == "list") {
                for (const std::string& n : design::list()) out += n + "\n";
                return;
            } else if (cmd == "add" && !arg.empty()) {
                const bool cone = arg == "cone";
                bool known = cone;
                for (int i = 0; i < static_cast<int>(std::size(design::kShapeNames)); ++i)
                    if (arg == design::kShapeNames[i]) addPart(static_cast<Shape>(i)), known = true;
                if (cone) addPart(Shape::Cylinder), selectedPart()->top = 0.0f, selectedPart()->name = "cone";
                if (!known) out += "unknown shape: " + arg + "\n";
            } else if (cmd == "select" && !arg.empty()) s.selected = std::clamp(std::atoi(arg.c_str()), -1, static_cast<int>(s.doc.parts.size()) - 1);
            else if (cmd == "delete") removeSelected();
            else if (cmd == "dup") duplicateSelected();
            else if (cmd == "iso") s.bench.view.iso = arg != "0";
            else if (cmd == "pixels") s.bench.view.gamePixels = arg != "0", s.bench.view.iso = s.bench.view.iso || s.bench.view.gamePixels;
            else if (cmd == "grid" && !arg.empty()) {
                s.doc.gridCells = std::clamp(std::atoi(arg.c_str()), 1, 64);
                changed();
            } else if (cmd == "ref" && a.size() > 3 && (arg == "prefab" || arg == "look")) {
                s.doc.references.push_back({arg, a.size() > 4 ? a[4] : "", a[3]});
                changed();
            } else if (cmd == "refclear") s.doc.references.clear(), changed();
            else if (cmd == "kind" && !arg.empty()) s.doc.kind = arg, changed();
            else if (cmd == "notes") {
                std::string text;
                for (std::size_t i = 2; i < a.size(); ++i) text += (i > 2 ? " " : "") + a[i];
                s.doc.notes = text, changed();
            } else if (!cmd.empty()) out += "unknown: " + cmd + "\n";
            out += describe();
        });
}

} // namespace dangine
