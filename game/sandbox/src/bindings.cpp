#include "bindings.h"

#include <dangine/cvar.h>

#include <array>

const std::vector<BindingDef>& bindingDefs() {
    static const std::vector<BindingDef> defs = {
        {Act::Forward, "bind_forward", "Move forward", "W"},
        {Act::Back, "bind_back", "Move back", "S"},
        {Act::Left, "bind_left", "Strafe left", "A"},
        {Act::Right, "bind_right", "Strafe right", "D"},
        {Act::Jump, "bind_jump", "Jump / fly up", "Space"},
        {Act::Down, "bind_down", "Fly down (noclip)", "C"},
        {Act::Run, "bind_run", "Run", "Left Shift"},
        {Act::Attack, "bind_attack", "Attack", "Mouse 1"},
        {Act::AttackAlt, "bind_attack_alt", "Second attack", "Mouse 2"},
        {Act::Use, "bind_use", "Use / talk", "E"},
        {Act::Potion, "bind_potion", "Drink potion", "Q"},
        {Act::Noclip, "bind_noclip", "Noclip", "N"},
        {Act::Edit, "bind_edit", "Edit mode", "F4"},
        {Act::Nudge, "bind_nudge", "Hold to nudge the selection (WASD, Space / C)", "Left Alt", true},
        {Act::GizmoMove, "bind_gizmo_move", "Gizmo: move", "T", true},
        {Act::GizmoRotate, "bind_gizmo_rotate", "Gizmo: rotate", "Y", true},
        {Act::GizmoScale, "bind_gizmo_scale", "Gizmo: scale", "U", true},
        {Act::GizmoFull, "bind_gizmo_full", "Hold for the full gizmo (up / down, pitch and roll rings)", "Left Ctrl", true},
        {Act::Fly, "bind_fly", "In game: fly out of body (back to it after)", "F5", true},
    };
    return defs;
}

void registerBindings() {
    for (const BindingDef& d : bindingDefs()) dangine::cvars().add(d.cvar, d.key, std::string(d.editor ? "key (editor): " : "key: ") + d.label);
}

dangine::Key boundKey(Act act) {
    struct Cached {
        const dangine::CVar* var = nullptr;
        std::uint64_t mod = ~0ull;
        dangine::Key key{};
    };
    static std::array<Cached, 32> cache;
    Cached& c = cache[static_cast<std::size_t>(act)];
    if (!c.var) c.var = dangine::cvars().find(bindingDefs()[static_cast<std::size_t>(act)].cvar);
    if (c.var && c.var->modificationCount != c.mod) {
        c.mod = c.var->modificationCount;
        c.key = dangine::keyFromName(c.var->value).value_or(static_cast<dangine::Key>(0));
    }
    return c.key;
}

bool held(const dangine::Input& in, Act act) {
    const dangine::Key k = boundKey(act);
    return static_cast<int>(k) != 0 && in.down(k);
}

bool hit(const dangine::Input& in, Act act) {
    const dangine::Key k = boundKey(act);
    return static_cast<int>(k) != 0 && in.pressed(k);
}
