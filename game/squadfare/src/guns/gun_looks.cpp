#include "guns/gun_looks.h"

#include "guns/gun.h"

#include <dangine/data_tables.h>
#include <dangine/look_references.h>
#include <dangine/prefab_files.h>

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
                    for (const Gun& g : gunKinds())
                        if (g.id == id && !g.model.empty())
                            return PrefabLook{{{.kind = PrefabLook::Kind::Model, .path = g.model, .size = glm::vec3(g.scale), .ground = true}}};
                    return PrefabLook{};
                });
                // The Mockup's Apply to game: the sized model's scale into the gun's file (saveGun). A gun's
                // scale is one number: the x.
                setLookReferenceApply("Weapons", id, [id](Scene&, const LookEdit& edit, std::string& message) {
                    for (Gun g : gunKinds()) {
                        if (g.id != id) continue;
                        g.scale = edit.scale.x;
                        if (!saveGun(g, message)) return false;
                        message = std::format("{}: scale {:.3g}{}", prefabFilePath(id), g.scale,
                                              edit.scale.x == edit.scale.y && edit.scale.x == edit.scale.z ? "" : "; a gun takes one scale, the x");
                        return true;
                    }
                    message = std::format("no gun {}", id);
                    return false;
                });
            }
        });
        return true;
    }();
    (void)done;
}

} // namespace squadfare
