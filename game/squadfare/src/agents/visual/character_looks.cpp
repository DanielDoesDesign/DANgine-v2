#include "agents/visual/character_looks.h"

#include "agents/visual/characters.h"
#include "agents/visual/torso.h"

#include <dangine/pixelcam/pixel_camera.h>

#include <dangine/components.h>
#include <dangine/look_references.h>
#include <dangine/scene.h>
#include <dangine/sprites8/sprites8.h>

#include <glm/trigonometric.hpp>

namespace squadfare {

using namespace dangine;

namespace {

// The cell an idle agent shows facing the camera: idle (else the first action), south (else the
// first direction it has), its first frame.
glm::vec4 idleFrame(const sprites8::Sheet& sheet) {
    const sprites8::Action* a = sheet.find("idle");
    if (!a && !sheet.actions.empty()) a = &sheet.actions.front();
    if (!a) return {0.0f, 0.0f, 1.0f, 1.0f};
    int row = a->clips[static_cast<std::size_t>(sprites8::Dir::Down)].row;
    for (std::size_t d = 0; row < 0 && d < a->clips.size(); ++d) row = a->clips[d].row;
    return sheet.uv(std::max(row, 0), 0);
}

// A live agent in the Mockup's scene: its sheet (as loadSingleSprite) or, for "", the player's
// three pieces, idle, turned `yawDeg` from facing the camera (south).
EntityId spawnCharacter(Scene& scene, glm::vec3 at, float yawDeg, const std::string& id) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Transform>(e, {.position = at});
    const float facing = 3.14159265f + glm::radians(yawDeg);
    if (id.empty()) {
        if (!loadLayeredSprites(scene, e)) return reg.destroy(e), kNoEntity;
        reg.get<sprites8::Sprite8>(e)->facingYaw = facing;
        return e;
    }
    const sprites8::Sheet* sheet = scene.renderer ? characterSheet(*scene.renderer, id) : nullptr;
    if (!sheet) return reg.destroy(e), kNoEntity;
    reg.add<sprites8::Sprite8>(e, {.sheet = sheet, .facingYaw = facing});
    reg.add<SpriteVisual>(e, {.facing = SpriteFacing::Camera, .depthOffset = 0.3f});
    reg.add<BlobShadow>(e, {.radius = 0.12f});
    return e;
}

} // namespace

void registerCharacterLooks() {
    static const bool done = [] {
        for (const std::string& id : characterIds()) {
            if (id == "random") continue;
            registerLookReference("Agents", id, [id](Renderer& r) {
                PrefabLook look;
                const sprites8::Sheet* sheet = characterSheet(r, id);
                if (!sheet) return look;
                const glm::vec2 size = sheet->size();
                look.parts.push_back({.kind = PrefabLook::Kind::Sprite, .size = {size.x, size.y, 1.0f}, .lift = sheet->lift(),
                                      .texture = sheet->texture, .uv = idleFrame(*sheet), .faceCamera = true});
                return look;
            }, [id](Scene& scene, glm::vec3 at, float yawDeg) { return spawnCharacter(scene, at, yawDeg, id); });
        }
        // The player's own three-piece look (no character picked: legs and torso), under the game camera's
        // pitch while it runs (the torso's lift follows it), else the iso camera's 30 degrees down.
        registerLookReference("Agents", "player (three-piece)", [](Renderer& r) {
            const pixelcam::PixelCamera* pc = pixelcam::PixelCamera::attached();
            return partsLook(r, pc && pc->orthoHeight() > 0.0f ? pc->unsnapped().pitch : -0.5235988f);
        }, [](Scene& scene, glm::vec3 at, float yawDeg) { return spawnCharacter(scene, at, yawDeg, ""); });
        // The spawned agents' systems (agentVisualSystem's last two): the direction cell by the Mockup's
        // camera, the torso over the legs at its pitch.
        setLookReferenceTick([](Scene& scene, float dt, const Camera& camera) {
            sprites8::sprites8System(scene, dt, camera.yaw);
            torsoDrawSystem(scene, camera);
        });
        return true;
    }();
    (void)done;
}

} // namespace squadfare
