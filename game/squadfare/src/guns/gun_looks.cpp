#include "guns/gun_looks.h"

#include "guns/gun.h"

#include <dangine/data_tables.h>
#include <dangine/look_references.h>

#include <format>

namespace squadfare {

using namespace dangine;

void registerGunLooks() {
    static const bool done = [] {
        onDataTableChanged("guns", [](const DataTable& t) {
            clearLookReferences("Weapons");
            for (int row = 0; row < t.rowCount(); ++row) {
                const std::string id = t.getString(row, "id");
                if (id.empty()) continue;
                registerLookReference("Weapons", id, [id](Renderer&) { // the row now: a scale or model edit shows
                    for (const GunSpec& g : gunSpecs())
                        if (g.id == id && !g.model.empty())
                            return PrefabLook{{{.kind = PrefabLook::Kind::Model, .path = g.model, .size = glm::vec3(g.scale), .ground = true}}};
                    return PrefabLook{};
                });
                // The Mockup's Apply to game: the sized model's scale into the gun's file (gun_file.h). A gun's
                // scale is one number: the x.
                setLookReferenceApply("Weapons", id, [id](Scene&, const LookEdit& edit, std::string& message) {
                    GunFile f;
                    std::string error;
                    if (!loadGunFile(id, f, &error)) return message = std::format("gun {}: {}", id, error), false;
                    f.scale = edit.scale.x;
                    if (!saveGunFile(f, &error)) return message = std::format("gun {}: {}", id, error), false;
                    reloadGunFiles();
                    message = std::format("guns/{}.json: scale {:.3g}{}", id, f.scale,
                                          edit.scale.x == edit.scale.y && edit.scale.x == edit.scale.z ? "" : "; a gun takes one scale, the x");
                    return true;
                });
            }
        });
        return true;
    }();
    (void)done;
}

} // namespace squadfare
