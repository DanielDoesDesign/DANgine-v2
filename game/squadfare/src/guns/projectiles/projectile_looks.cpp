#include "guns/projectiles/projectile_looks.h"

#include "common/dot_sprite.h"
#include "guns/projectiles/projectiles.h"

#include <dangine/data_tables.h>
#include <dangine/look_references.h>
#include <dangine/primitives.h>

#include <algorithm>
#include <format>
#include <map>
#include <memory>

namespace squadfare {

using namespace dangine;

namespace {

constexpr const char* kFolder = "Projectiles";

// One mesh per look, kept: a look's Mesh part is uploaded once per pointer (prefab_look.h). Made again
// when the row changes (its key is the row's look).
std::shared_ptr<const MeshData> meshFor(const Projectiles::Look& look) {
    static std::map<std::string, std::shared_ptr<const MeshData>> kept;
    std::shared_ptr<const MeshData>& m = kept[std::format("{} {} {} {}", look.mesh, look.radius, look.height, look.design)];
    if (!m) {
        MeshData data;
        if (!Projectiles::lookMesh(look, data)) return nullptr;
        m = std::make_shared<const MeshData>(std::move(data));
    }
    return m;
}

// The row's look now (the table may have changed since it was listed); as Projectiles::dress, flying
// level (+z), lifted so its lowest point is on the ground.
PrefabLook lookOf(Renderer& r, const std::string& id) {
    PrefabLook look;
    const DataTable* t = dataTable("projectile_visuals");
    if (!t) return look;
    for (int row = 0; row < t->rowCount(); ++row) {
        if (t->getString(row, "id") != id) continue;
        const Projectiles::Look l = Projectiles::readLook(*t, row);
        if (const std::shared_ptr<const MeshData> mesh = l.mesh == "dot" ? nullptr : meshFor(l)) {
            float low = 0.0f;
            for (std::size_t i = 0; i < mesh->vertices.size(); ++i) low = i ? std::min(low, mesh->vertices[i].position.y) : mesh->vertices[i].position.y;
            look.parts.push_back({.kind = PrefabLook::Kind::Mesh, .mesh = mesh, .offset = {0.0f, -low, 0.0f},
                                  .colour = l.mesh == "design" ? glm::vec3(1.0f) : l.colour});
        } else { // the dot: a camera-facing sprite, its centre a radius up
            look.parts.push_back({.kind = PrefabLook::Kind::Sprite, .size = {l.radius * 2.0f, l.radius * 2.0f, 1.0f}, .offset = {0.0f, l.radius, 0.0f},
                                  .lift = -l.radius, .texture = dotSprite(r, l.colour), .faceCamera = true});
        }
        break;
    }
    return look;
}

} // namespace

void registerProjectileLooks() {
    static const bool done = [] {
        onDataTableChanged("projectile_visuals", [](const DataTable& t) {
            clearLookReferences(kFolder);
            for (int row = 0; row < t.rowCount(); ++row) {
                const std::string id = t.getString(row, "id");
                if (!id.empty()) registerLookReference(kFolder, id, [id](Renderer& r) { return lookOf(r, id); });
            }
        });
        return true;
    }();
    (void)done;
}

} // namespace squadfare
