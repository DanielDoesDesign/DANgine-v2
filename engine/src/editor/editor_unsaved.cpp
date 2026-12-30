// Unsaved entities: the level's entities not as its file has them (editor.h, Editor::Unsaved).
//
// The file is the saved level. The editor's document holds it plus everything since: entities placed,
// moved, edited or deleted, all live in the scene at once (nothing reloads). Each entity entry carries
// a runtime "_id" (never written), and saved_ keeps the document as last opened or saved, so the
// unsaved list is their difference, by id:
//   added:   an id the file has not (placed, duplicated);
//   changed: an id whose entry differs from the file's (moved, turned, scaled, a param);
//   removed: an id the file has that the document no longer does (deleted: gone from the scene now).
// Save merges it all into the file (saved_ is the document again); Revert drops it (the document is
// saved_ again and the level loads from it: the one edit that reloads, on purpose).
#include <dangine/editor/editor.h>

#include <dangine/debug_draw.h>
#include <dangine/levels.h>
#include <dangine/probe.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <format>
#include <map>
#include <set>

namespace dangine {

using json = nlohmann::ordered_json;

namespace {
constexpr const char* kId = "_id";

int idOf(const json& e) { return e.is_object() && e.contains(kId) && e[kId].is_number_integer() ? e[kId].get<int>() : 0; }

// An entry as compared: its id dropped, its parent named by the parent's id (indices shift on deletes).
std::string comparable(const json& entries, const json& e) {
    json c = e;
    c.erase(kId);
    if (c.contains("parent") && c["parent"].is_number_integer()) {
        const int p = c["parent"].get<int>();
        c["parent"] = p >= 0 && p < static_cast<int>(entries.size()) ? idOf(entries[static_cast<std::size_t>(p)]) : -1;
    }
    return c.dump();
}
} // namespace

void Editor::syncIds() {
    auto it = doc_.find("entities");
    if (it == doc_.end() || !it->is_array()) return;
    std::set<int> seen;
    for (json& e : *it) {
        if (!e.is_object()) continue;
        int id = idOf(e);
        if (id <= 0 || seen.contains(id)) e[kId] = id = nextEntryId_++; // new, or a copy of another's
        seen.insert(id);
        nextEntryId_ = std::max(nextEntryId_, id + 1);
    }
}

void Editor::snapshotSaved() {
    syncIds();
    saved_ = doc_;
    ++revision_;
}

json Editor::fileDoc() const {
    json doc = doc_;
    doc.erase("_level");
    if (auto it = doc.find("entities"); it != doc.end() && it->is_array())
        for (json& e : *it)
            if (e.is_object()) e.erase(kId);
    return doc;
}

const Editor::Unsaved& Editor::unsaved() const {
    if (unsavedFor_ == revision_) return unsaved_;
    unsavedFor_ = revision_;
    unsaved_ = {};
    const json none = json::array();
    const auto list = [&none](const json& doc) -> const json& {
        const auto it = doc.find("entities");
        return it != doc.end() && it->is_array() ? *it : none;
    };
    const json& now = list(doc_);
    const json& was = list(saved_);
    std::map<int, std::string> file; // id -> the file's entry, comparable
    for (const json& e : was) file[idOf(e)] = comparable(was, e);
    std::set<int> present;
    for (int i = 0; i < static_cast<int>(now.size()); ++i) {
        const json& e = now[static_cast<std::size_t>(i)];
        const int id = idOf(e);
        present.insert(id);
        const auto f = file.find(id);
        if (id <= 0 || f == file.end()) unsaved_.added.push_back(i);
        else if (f->second != comparable(now, e)) unsaved_.changed.push_back(i);
    }
    for (const json& e : was)
        if (!present.contains(idOf(e))) unsaved_.removed.push_back(e.value("type", std::string("?")));
    return unsaved_;
}

bool Editor::entryUnsaved(int index) const {
    const Unsaved& u = unsaved();
    return std::ranges::find(u.added, index) != u.added.end() || std::ranges::find(u.changed, index) != u.changed.end();
}

bool Editor::entityUnsaved(EntityId e) const {
    const LevelRef* ref = scene_ ? scene_->registry.get<LevelRef>(e) : nullptr;
    return ref && entryUnsaved(ref->index);
}

void Editor::revertLevel() {
    if (saved_.is_null()) return;
    doc_ = saved_;
    undo_.clear(), redo_.clear();
    dirty_ = false;
    selected_ = -1;
    toSelect();
    reload(); // the file's level, as loaded
    status_ = "Reverted to the saved level";
}

void Editor::reapplyEntry(int index) {
    const EntityId e = entityFor(index);
    const json* it = entry(index);
    if (e == kNoEntity || !it) return;
    applyEntryParams(*scene_, e, nlohmann::json(*it), index);
}

void Editor::removeLive(int index) {
    const EntityId gone = entityFor(index);
    if (gone != kNoEntity) {
        // Its children stay in the level (unparentRemoved makes them roots in the document): where
        // they stand in the world, no longer under it.
        const std::vector<EntityId> kids = childrenOf(*scene_, gone);
        for (const EntityId k : kids) {
            if (!scene_->registry.has<LevelRef>(k)) continue; // what the prefab brought along goes with it
            const Transform world = worldPose(scene_->registry, k);
            detachChild(*scene_, gone, k);
            if (Transform* t = scene_->registry.get<Transform>(k)) *t = world;
        }
        scene_->registry.destroy(gone);
    }
    scene_->registry.each<LevelRef>([index](EntityId, LevelRef& r) {
        if (r.index > index) --r.index; // the entries after it moved up
    });
}

void Editor::drawUnsavedMarks() {
    const Unsaved& u = unsaved();
    if (u.added.empty() && u.changed.empty()) return;
    const glm::vec4 colour(1.0f, 0.85f, 0.2f, 1.0f);
    scene_->registry.each<LevelRef, Transform>([&](EntityId e, LevelRef& ref, Transform&) {
        if (!entryUnsaved(ref.index)) return;
        AABB box;
        const glm::vec3 top = entityTreeBounds(*scene_, e, box) ? glm::vec3((box.min.x + box.max.x) * 0.5f, box.max.y, (box.min.z + box.max.z) * 0.5f)
                                                                : worldPosition(*scene_, e) + glm::vec3(0.0f, 1.0f, 0.0f);
        debug::text(top + glm::vec3(0.0f, 0.35f, 0.0f), "*", colour);
    });
}

} // namespace dangine
