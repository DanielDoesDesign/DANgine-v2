#include "component_catalogue.h"

#include "component_index.h"
#include "entity_tab_ui.h"
#include "open_source.h"
#include "type_docs_ui.h"

#include <dangine/console.h>
#include <dangine/editor/frames.h>
#include <dangine/files.h>
#include <dangine/parallel_task.h>
#include <dangine/reflect.h>
#include <dangine/scene_tree.h>

#include <imgui.h>
#include <imgui_internal.h> // ImStristr
#include <imgui_stdlib.h>

#include <algorithm>
#include <exception>
#include <format>
#include <map>

namespace dangine {

using entitytab::componentHelp;
using entitytab::helpMark;
using entitytab::tooltip;

namespace {

struct Catalogue {
    ComponentIndex index;
    std::string error;
    std::string picked; // a component's full name
    std::string filter;
    bool reviewOnly = false;
    ParallelTask reading; // fills index and error, which nothing else touches until it has finished; last: joined first
};
Catalogue& cat() {
    static Catalogue c;
    return c;
}

void startReading() {
    const std::filesystem::path gameFolder = sourceAssets().parent_path(); // <root>/game/squadfare/assets
    const std::filesystem::path root = sourceRoot();
    cat().reading.execute([root, game = gameFolder.filename().string(), used = usedComponentTypes()](ParallelTask&) {
        Catalogue& c = cat();
        c.error.clear();
        try {
            if (!std::filesystem::exists(root / "engine")) c.error = "The source code is not at " + root.generic_string();
            else c.index = readComponentIndex(root, game, used);
        } catch (const std::exception& e) {
            c.error = std::string("Reading the source failed: ") + e.what();
        }
    });
}

bool isForReview(const ComponentEntry& c) { return c.origin != ComponentOrigin::Game && c.origin != ComponentOrigin::Engine; }

// The part of the code that adds it, when it is another game's.
std::string otherGameOf(const ComponentEntry& c) {
    for (const ComponentFile& f : c.files)
        if (f.does(ComponentAccess::Adds) && f.part != "tests") return f.part;
    return "other game";
}

std::string originName(const ComponentEntry& c) {
    switch (c.origin) {
    case ComponentOrigin::Game: return "in use";
    case ComponentOrigin::Engine: return "in use (engine)";
    case ComponentOrigin::EngineOnly: return "engine only";
    case ComponentOrigin::OtherGame: return otherGameOf(c) + " only";
    default: return "never added";
    }
}
std::string originHelp(const ComponentEntry& c) {
    const std::string& game = cat().index.game;
    switch (c.origin) {
    case ComponentOrigin::Game: return "in use: " + game + "'s code puts it on entities.";
    case ComponentOrigin::Engine: return "in use (engine): the engine puts it on entities, and " + game + "'s code works with it.";
    case ComponentOrigin::EngineOnly:
        return "engine only: the engine puts it on entities, but " + game + "'s code never names it. That can be right (the engine's own "
               "bookkeeping), or a feature only another game used. The files below say which.";
    case ComponentOrigin::OtherGame:
        return otherGameOf(c) + " only: no code in the engine or " + game + " puts it on an entity; only " + otherGameOf(c) +
               " does. Engine files that read it do nothing in " + game + ".";
    default:
        return "never added: no line of code puts it on an entity by name (tests left out). Likely left over, unless a helper adds it: check the files below.";
    }
}
ImVec4 originColour(ComponentOrigin o) {
    switch (o) {
    case ComponentOrigin::Game: return {0.35f, 0.8f, 0.45f, 1.0f};
    case ComponentOrigin::Engine: return {0.4f, 0.65f, 0.95f, 1.0f};
    case ComponentOrigin::EngineOnly: return {0.9f, 0.8f, 0.35f, 1.0f};
    default: return {0.95f, 0.5f, 0.35f, 1.0f};
    }
}

const ComponentEntry* findEntry(const std::string& full) {
    const auto it = std::ranges::find(cat().index.entries, full, &ComponentEntry::full);
    return it == cat().index.entries.end() ? nullptr : &*it;
}

// Its name; with its namespace when another has the same one.
std::string labelOf(const ComponentEntry& c) {
    return std::ranges::count(cat().index.entries, c.name, &ComponentEntry::name) > 1 ? c.full : c.name;
}

std::string reflectedText(const ComponentEntry& c) {
    const bool reflected = std::ranges::any_of(c.files, [](const ComponentFile& f) { return f.part != "tests" && f.does(ComponentAccess::Reflects); });
    if (!reflected) return "name only: its fields are not described to the editor (not reflected), so the inspector cannot edit them";
    const TypeInfo* t = findType(c.full) ? findType(c.full) : findType(c.name);
    return t && t->live ? "read only: its fields show, but the game writes them while it runs" : "editable: its fields are described to the editor (reflected)";
}

// "adds it, checks for it"
std::string accessSummary(const ComponentFile& f) {
    std::string out;
    for (const ComponentAccess a : {ComponentAccess::Adds, ComponentAccess::Reads, ComponentAccess::Checks, ComponentAccess::Removes, ComponentAccess::Reflects})
        if (f.does(a)) out += (out.empty() ? "" : ", ") + std::string(accessName(a));
    return out.empty() ? accessName(ComponentAccess::Names) : out;
}

void showRow(const ComponentEntry& c) {
    Catalogue& s = cat();
    const std::string tag = originName(c);
    if (ImGui::Selectable(std::format("{}##{}", labelOf(c), c.full).c_str(), c.full == s.picked)) s.picked = c.full;
    const std::string help = componentHelp(c.name);
    tooltip(std::format("{}\n\n{}\n\nUsed in {} files. Click to see its fields and the files.", help.empty() ? c.comment.empty() ? c.full : c.comment : help,
                        originHelp(c), c.files.size()));
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(tag.c_str()).x));
    ImGui::TextColored(originColour(c.origin), "%s", tag.c_str());
}

void showFile(const ComponentFile& f) {
    const bool open = ImGui::TreeNodeEx(f.path.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth);
    tooltip(f.path + "\n\n" + accessSummary(f) + ".\n\nOpen it to see the lines.");
    ImGui::Indent();
    ImGui::TextDisabled("%s", accessSummary(f).c_str());
    ImGui::Unindent();
    if (!open) return;
    for (const ComponentLine& l : f.lines) {
        ImGui::TextDisabled("%d", l.line);
        ImGui::SameLine();
        ImGui::TextUnformatted(l.text.c_str());
        tooltip(std::format("{}:{} {}", f.path, l.line, accessName(l.access)));
    }
    ImGui::TreePop();
}

std::string describeEntry(const ComponentEntry& c) {
    std::string out = std::format("{} ({}): {}\n  defined: {}\n  {}\n", c.name, c.full, originName(c),
                                  c.file.empty() ? "not found in the source" : std::format("{}:{}", c.file, c.line), reflectedText(c));
    out += "  fields:\n" + entitytab::describeFields(c, cat().index.types, 2) + "  files:\n";
    for (const ComponentFile& f : c.files) {
        out += std::format("  [{}] {}: {} (", f.part, f.path, accessSummary(f));
        for (std::size_t i = 0; i < f.lines.size(); ++i) out += std::format("{}{}", i ? ", " : "", f.lines[i].line);
        out += ")\n";
    }
    return out;
}

// Every component under who adds it, then what the two sources disagree on.
std::string describeCatalogue() {
    const ComponentIndex& index = cat().index;
    std::map<std::string, std::vector<std::string>> byOrigin;
    int inProgram = 0;
    std::string lost;
    for (const ComponentEntry& c : index.entries) {
        byOrigin[originName(c)].push_back(labelOf(c));
        inProgram += c.inProgram;
        if (c.file.empty()) lost += " " + c.full;
    }
    std::string out = std::format("{} components: {} in this program, {} only in code not built into it; {} files read in {:.1f} s\n", index.entries.size(), inProgram,
                                  index.entries.size() - static_cast<std::size_t>(inProgram), index.filesRead, cat().reading.elapsedSeconds());
    for (const auto& [origin, names] : byOrigin) {
        out += std::format("{} ({}):", origin, names.size());
        for (const std::string& n : names) out += " " + n;
        out += "\n";
    }
    out += "no definition found:" + (lost.empty() ? " none" : lost) + "\nunclear uses:";
    for (const std::string& u : index.unclear) out += "\n  " + u;
    out += index.unclear.empty() ? " none\n" : "\n";
    out += "used like a component, not recorded as one (services, states):";
    for (const std::string& n : index.notRecorded) out += " " + n;
    return out + "\n";
}

} // namespace

void componentCatalogueList() {
    Catalogue& s = cat();
    ImGui::TextUnformatted("All components");
    helpMark("Every kind of component in the code, whether or not anything carries one now. Click one to see its fields and the files "
             "that use it at the right.\n\n"
             "Nobody keeps this list by hand. Each component the program's code uses records itself when the program starts; the "
             "source files are then read to find who uses each, and to add the components of a game that is not built in (the sandbox).\n\n"
             "The word at the right says who puts it on entities. Orange and yellow ones are worth a decision: nothing in this game adds them.");
    if (!s.reading.isStarted()) startReading();
    if (!s.reading.isFinished()) {
        editor::keepFramesComing(); // so the list shows once it is read
        return ImGui::TextDisabled("Reading the source...");
    }
    if (!s.error.empty()) return ImGui::TextWrapped("%s", s.error.c_str());
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##component_filter", "filter", &s.filter);
    ImGui::Checkbox("To review", &s.reviewOnly);
    tooltip("Only the ones this game does not put to use: added by another game only, by the engine only, or by nobody.");
    ImGui::SameLine();
    const bool again = ImGui::Button("Read again");
    tooltip("Reads the source files again, after the code has changed. A new component also needs the program built again.");

    std::vector<std::string> parts; // the engine, its modules, then the games
    std::map<std::string, std::vector<const ComponentEntry*>> byPart;
    for (const ComponentEntry& c : s.index.entries) {
        if (s.reviewOnly && !isForReview(c)) continue;
        if (!s.filter.empty() && !ImStristr(c.full.c_str(), nullptr, s.filter.c_str(), nullptr)) continue;
        const std::string part = c.part.empty() ? "source not found" : c.part;
        if (!byPart.contains(part)) parts.push_back(part);
        byPart[part].push_back(&c);
    }
    const auto rank = [&](const std::string& p) { return p == "engine" ? 0 : p == "editor" ? 1 : p.starts_with("module ") ? 2 : p == s.index.game ? 3 : 4; };
    std::ranges::sort(parts, [&](const std::string& a, const std::string& b) { return rank(a) != rank(b) ? rank(a) < rank(b) : a < b; });
    ImGui::BeginChild("##components", ImVec2(0, 0), ImGuiChildFlags_Borders);
    for (const std::string& part : parts) {
        if (!ImGui::CollapsingHeader(std::format("{} ({})###part_{}", part, byPart[part].size(), part).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) continue;
        for (const ComponentEntry* c : byPart[part]) showRow(*c);
    }
    if (parts.empty()) ImGui::TextDisabled("None match");
    ImGui::EndChild();
    if (again) startReading(); // last: the rows above point into the index
}

bool isCatalogueComponentPicked() { return !cat().picked.empty(); }
void clearCatalogueComponent() { cat().picked.clear(); }

void catalogueComponentDetails() {
    Catalogue& s = cat();
    if (!s.reading.isFinished()) return ImGui::TextDisabled("Reading the source...");
    const ComponentEntry* c = findEntry(s.picked);
    if (!c) return ImGui::TextDisabled("%s is no longer in the code", s.picked.c_str());
    ImGui::SeparatorText(c->name.c_str());
    ImGui::TextColored(originColour(c->origin), "%s", originName(*c).c_str());
    tooltip(originHelp(*c));
    if (const std::string help = componentHelp(c->name); !help.empty()) ImGui::TextWrapped("%s", help.c_str());
    if (isForReview(*c)) ImGui::TextWrapped("%s", originHelp(*c).c_str());
    ImGui::TextDisabled("%s", c->full.c_str());
    ImGui::TextWrapped("%s", reflectedText(*c).c_str());

    ImGui::SeparatorText("Fields");
    helpMark("The component as it is written in the code: a struct, each line a field with its starting value. Like the variables at the "
             "top of a Godot script.\n\nHover a type to read what it is. A field with an arrow is made of a type of our own: open it to see "
             "that type's fields, or the choices it allows.\n\nTo edit the values of a real one, pick a prefab that carries it.");
    if (c->file.empty()) {
        ImGui::TextDisabled("Its definition was not found in the source");
    } else {
        ImGui::TextDisabled("%s:%d", c->file.c_str(), c->line);
        if (!c->comment.empty()) ImGui::TextWrapped("%s", c->comment.c_str());
        entitytab::typeFieldsTable(*c, s.index.types);
        if (ImGui::TreeNode("As written in the code")) {
            ImGui::BeginChild("##code", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_HorizontalScrollbar);
            ImGui::TextUnformatted(c->code.c_str());
            ImGui::EndChild();
            ImGui::TreePop();
        }
    }

    ImGui::SeparatorText(std::format("Files that use it ({})", c->files.size()).c_str());
    helpMark("Every source file that works with this component, by who owns the file.\n\n"
             "adds it: puts it on an entity.\nreads or changes it: gets it from an entity, or runs over every entity that has one.\n"
             "checks for it: asks whether an entity has one.\nremoves it: takes it off.\ndescribes its fields: reflection, for the editor.\n"
             "names it: mentions the type only (a function that is handed one, for example).\n\nOpen a file to see the lines.");
    for (std::size_t i = 0; i < c->files.size();) {
        std::size_t end = i;
        while (end < c->files.size() && c->files[end].part == c->files[i].part) ++end;
        const std::string& part = c->files[i].part;
        if (ImGui::CollapsingHeader(std::format("{} ({})###files_{}", part, end - i, part).c_str(), ImGuiTreeNodeFlags_DefaultOpen))
            for (std::size_t k = i; k < end; ++k) showFile(c->files[k]);
        i = end;
    }
    if (c->files.empty()) ImGui::TextDisabled("None");
}

void componentFieldDocs(const std::string& full, bool filesButton) {
    Catalogue& s = cat();
    if (!s.reading.isStarted()) startReading();
    if (!s.reading.isFinished()) return ImGui::TextDisabled("Reading the source...");
    const auto it = std::ranges::find_if(s.index.entries, [&](const ComponentEntry& c) { return c.inProgram && c.full == full; });
    if (it == s.index.entries.end() || it->file.empty()) return ImGui::TextDisabled("Its definition was not found in the source");
    entitytab::typeFieldsTable(*it, s.index.types);
    if (!filesButton) return;
    if (ImGui::SmallButton("Files that use it")) s.picked = full;
    tooltip("Shows this component as the list of all components does: what it is, and every file that works with it.");
}

bool findComponentDefinition(const std::string& full, std::string& file, int& line) {
    const Catalogue& s = cat();
    if (!s.reading.isFinished()) return false;
    const auto it = std::ranges::find_if(s.index.entries, [&](const ComponentEntry& c) { return c.inProgram && c.full == full; });
    if (it == s.index.entries.end() || it->file.empty()) return false;
    file = it->file, line = it->line;
    return true;
}

void registerComponentCatalogue() {
    console().addCommand("ed_components", "ed_components [name]: every component in the code by who adds it (the Entity tab's list); with a name, picks it in "
                                          "the tab and lists the files that use it",
                         [](const Console::Args& a, std::string& out) {
                             Catalogue& s = cat();
                             if (!s.reading.isStarted()) startReading();
                             s.reading.wait();
                             if (!s.error.empty()) return void(out += s.error + "\n");
                             if (a.size() < 2) return void(out += describeCatalogue());
                             bool found = false;
                             for (const ComponentEntry& c : s.index.entries) {
                                 if (c.name != a[1] && c.full != a[1]) continue;
                                 found = true;
                                 s.picked = c.full;
                                 out += describeEntry(c);
                             }
                             if (!found) out += "no component " + a[1] + "\n";
                         });
}

} // namespace dangine
