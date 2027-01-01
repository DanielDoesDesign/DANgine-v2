#pragma once
// The Level tab's component inspector (Editor::componentsUi) on an entity of a bench's scene: the same
// sections, fields and tweaks, except that an edit changes the bench's copy alone until the user keeps it
// (right click: for all of its kind). The tab keeps one of these per thing built.
//
// benchComponentsUi draws the whole panel, the same in every tab: the entity and its children, and every
// component on the one picked.
//
//   benchComponentsUi(benchScene, root, picked, inspector, kind); // in a workspace's panel
#include <dangine/registry.h>
#include <dangine/scene_tree.h>

#include <nlohmann/json.hpp>

#include <functional>
#include <map>
#include <set>
#include <string>

namespace dangine {

struct BenchInspector {
    std::string picked;  // the component last clicked (its shapes drawn by the tab)
    std::string noKeep;  // why edits cannot be kept for the kind ("" they can); set by the tab
    // The values before the first edit of each field ("entity Component.field"): a kept edit's "was".
    // Cleared by the tab when it builds again.
    std::map<std::string, nlohmann::json> before;
    bool addRemove = false; // an X on each component, and Add component under them (the Entity tab)
    std::string removing;   // the component (full name) whose X asked "are you sure"
    std::set<std::string> added; // "entity Component" put on here by hand, not by the recipe: cannot be kept. Cleared with `before`
    std::string addFilter;
    bool saves = false;  // the tab can save the copy into its prefab's file (prefab_files.h)
    bool filesButton = false; // "Files that use it" under a component's fields (the Entity tab)
    // Filled by benchComponentsUi:
    std::function<std::string(const ComponentType&)> tip;  // a component's tooltip
    std::function<void(const ComponentType&)> mark;        // drawn at the right of its row
    float rowEnd = 0.0f;                                   // pixels the row leaves free at its right (for the X)
    std::function<void(const ComponentType&)> docs;        // drawn under its fields when it is open
};

// `root` (built as `kind`) and its children, one `picked`, then that one's components.
void benchComponentsUi(Scene& bench, EntityId root, EntityId& picked, BenchInspector& inspector, const std::string& kind);
// The same as text: each entity, and its components with how the editor can show each.
std::string describeComponents(const Scene& scene, EntityId root);
// The components' sections alone.
void studioComponentsUi(Scene& bench, EntityId e, BenchInspector& inspector);

} // namespace dangine
