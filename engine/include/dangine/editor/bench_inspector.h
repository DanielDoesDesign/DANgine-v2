#pragma once
// The Level tab's component inspector (Editor::componentsUi) on an entity of a bench's scene: the same
// sections, fields and tweaks, except that an edit changes the bench's copy alone until the user keeps it
// (right click: for all of its kind). The tab keeps one of these per thing built.
//
//   studioComponentsUi(benchScene, entity, inspector); // in a workspace's panel
#include <dangine/registry.h>
#include <dangine/scene_tree.h>

#include <nlohmann/json.hpp>

#include <functional>
#include <map>
#include <string>

namespace dangine {

struct BenchInspector {
    std::string picked;  // the component last clicked (its shapes drawn by the tab)
    std::string noKeep;  // why edits cannot be kept for the kind ("" they can); set by the tab
    // The values before the first edit of each field ("entity Component.field"): a kept edit's "was".
    // Cleared by the tab when it builds again.
    std::map<std::string, nlohmann::json> before;
    std::function<std::string(const ComponentType&)> tip;  // a component's tooltip
    std::function<void(const ComponentType&)> mark;        // drawn at the right of its row
    std::function<void(const ComponentType&)> docs;        // drawn under its fields when it is open
};

void studioComponentsUi(Scene& bench, EntityId e, BenchInspector& inspector);

} // namespace dangine
