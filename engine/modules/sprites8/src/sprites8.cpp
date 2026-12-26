#include <dangine/sprites8/sprites8.h>

#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace dangine::sprites8 {

namespace {
constexpr float kPi = 3.14159265358979f;
}

Pick pickFrame(const Sheet& sheet, std::string_view action, float clock, float facingYaw, float cameraYaw, Dir previous) {
    Pick p;
    p.action = sheet.find(action);
    if (!p.action) p.action = sheet.find("idle");
    if (!p.action && !sheet.actions.empty()) p.action = &sheet.actions.front();
    if (!p.action) return p;
    p.dir = pickDir(facingYaw, cameraYaw, p.action->available(), previous);
    const Clip& clip = p.action->clips[static_cast<std::size_t>(p.dir)];
    p.row = clip.row;
    const int step = static_cast<int>(std::floor(std::max(clock, 0.0f) * p.action->fps + 1e-4f));
    if (clip.frames <= 0) return p;
    if (p.action->loop) {
        p.frame = step % clip.frames;
    } else {
        p.frame = std::min(step, clip.frames - 1);
        p.finished = step >= clip.frames - 1;
    }
    return p;
}

void sprites8System(Scene& scene, float dt, float cameraYaw) {
    Registry& reg = scene.registry;
    reg.each<Sprite8>([&](EntityId e, Sprite8& s) {
        if (!s.sheet) return;
        if (s.playing != s.action) s.playing = s.action, s.clock = 0.0f;
        else s.clock += dt;
        const Pick p = pickFrame(*s.sheet, s.playing, s.clock, s.facingYaw, cameraYaw, s.dir);
        if (!p.action) return;
        s.dir = p.dir, s.row = p.row, s.frame = p.frame, s.finished = p.finished;
        SpriteVisual* v = reg.get<SpriteVisual>(e);
        if (!v) v = &reg.add<SpriteVisual>(e, {.facing = SpriteFacing::Camera});
        v->texture = s.sheet->texture;
        v->uvRect = s.sheet->uv(p.row, p.frame);
        v->size = s.sheet->size();
        v->lift = s.sheet->lift();
        v->frames = 1;
        v->overlay = 0;
        if (s.overlay) { // the same action, direction and frame from the second sheet
            const Pick o = pickFrame(*s.overlay, s.playing, s.clock, s.facingYaw, cameraYaw, s.dir);
            if (o.action) v->overlay = s.overlay->texture, v->overlayUv = s.overlay->uv(o.row, o.frame);
        }
    });
}

void registerSprites8(Scene& scene) {
    Scene* sc = &scene;
    const auto player = [sc]() -> Sprite8* { return sc->registry.get<Sprite8>(sc->playerEntity); };
    watch("sp8_count", [sc] { return static_cast<double>(sc->registry.count<Sprite8>()); }, "characters drawn from direction sheets (sprites8)");
    watch("sp8_dir", [player] { const Sprite8* s = player(); return s ? static_cast<double>(s->dir) : -1.0; },
          "the player's sprite direction on screen (0 up/back, clockwise to 7 up_left; -1 none)");
    watch("sp8_row", [player] { const Sprite8* s = player(); return s ? static_cast<double>(s->row) : -1.0; },
          "the atlas row of the player's sprite (its action and direction)");
    watch("sp8_frame", [player] { const Sprite8* s = player(); return s ? static_cast<double>(s->frame) : -1.0; },
          "the frame of the player's sprite in its row");
    watch("sp8_finished", [player] { const Sprite8* s = player(); return s && s->finished ? 1.0 : 0.0; },
          "1 when the player's one-shot sprite action (death) is on its last frame");
    const auto target = [sc](const Console::Args& a, std::size_t at) -> Sprite8* {
        const EntityId e = a.size() > at ? static_cast<EntityId>(std::stoul(a[at])) : sc->playerEntity;
        return sc->registry.get<Sprite8>(e);
    };
    console().addCommand("sp8_action", "sp8_action <name> [entity]: play a sprite action (idle, walk, run, death) on the player or an entity",
                         [target](const Console::Args& a, std::string& out) {
                             Sprite8* s = a.size() > 1 ? target(a, 2) : nullptr;
                             if (!s) return void(out += "usage: sp8_action <name> [entity] (on something with a Sprite8)\n");
                             s->action = a[1];
                             out += std::format("{}{}\n", a[1], s->sheet && s->sheet->find(a[1]) ? "" : " (not in the sheet: idle)");
                         });
    console().addCommand("sp8_face", "sp8_face <degrees> [entity]: turn a sprite's facing in the world (0 north/-Z, 90 west/-X)",
                         [target](const Console::Args& a, std::string& out) {
                             Sprite8* s = a.size() > 1 ? target(a, 2) : nullptr;
                             if (!s) return void(out += "usage: sp8_face <degrees> [entity] (on something with a Sprite8)\n");
                             s->facingYaw = std::stof(a[1]) * kPi / 180.0f;
                             out += "ok\n";
                         });
}

} // namespace dangine::sprites8
