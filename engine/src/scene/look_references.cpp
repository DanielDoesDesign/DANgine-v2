// Reference looks (look_references.h): a list the game fills, the Mockup tab reads.
#include <dangine/look_references.h>

#include <algorithm>

namespace dangine {

namespace {
std::vector<LookReference>& list() {
    static std::vector<LookReference> l;
    return l;
}
LookTick& tickFn() {
    static LookTick t;
    return t;
}
} // namespace

void registerLookReference(std::string folder, std::string name, std::function<PrefabLook(Renderer&)> look, LookSpawn spawn) {
    for (LookReference& r : list())
        if (r.folder == folder && r.name == name) {
            r.look = std::move(look), r.spawn = std::move(spawn);
            return;
        }
    list().push_back({std::move(folder), std::move(name), std::move(look), std::move(spawn)});
}

bool setLookReferenceApply(std::string_view folder, std::string_view name, LookApply apply) {
    for (LookReference& r : list())
        if (r.folder == folder && r.name == name) {
            r.apply = std::move(apply);
            return true;
        }
    return false;
}

void setLookReferenceTick(LookTick tick) { tickFn() = std::move(tick); }
const LookTick& lookReferenceTick() { return tickFn(); }

void clearLookReferences(std::string_view folder) {
    std::erase_if(list(), [&](const LookReference& r) { return r.folder == folder; });
}

const std::vector<LookReference>& lookReferences() { return list(); }

const LookReference* findLookReference(std::string_view folder, std::string_view name) {
    for (const LookReference& r : list())
        if (r.folder == folder && r.name == name) return &r;
    return nullptr;
}

} // namespace dangine
