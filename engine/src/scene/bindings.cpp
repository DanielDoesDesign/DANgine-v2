#include <dangine/bindings.h>

#include <dangine/cvar.h>

#include <array>
#include <map>

namespace dangine {

namespace {

std::vector<BindingDef>& defs() {
    static std::vector<BindingDef> list;
    return list;
}

// The engine's actions, in Act order, and how many come before the game's.
const BindingDef kEngine[] = {
    {"bind_forward", "Move forward", "W"},
    {"bind_back", "Move back", "S"},
    {"bind_left", "Strafe left", "A"},
    {"bind_right", "Strafe right", "D"},
    {"bind_jump", "Jump / fly up", "Space"},
    {"bind_down", "Fly down (noclip)", "C"},
    {"bind_run", "Run", "Left Shift"},
    {"bind_noclip", "Noclip", "N"},
    {"bind_edit", "Quick Edit", "F4"},
    {"bind_nudge", "Hold to nudge the selection (WASD, Space / C)", "Left Alt", true},
    {"bind_gizmo_move", "Gizmo: move", "T", true},
    {"bind_gizmo_rotate", "Gizmo: rotate", "Y", true},
    {"bind_gizmo_scale", "Gizmo: scale", "U", true},
    {"bind_gizmo_full", "Hold for the full gizmo (up / down, pitch and roll rings)", "Left Ctrl", true},
    {"bind_fly", "Editor 3D view: fly, and back to its home camera (the game's view or iso)", "F5", true},
    {"bind_studio", "Open the studio: the game stops, the level opens as from its file", "F10"},
};
constexpr int kMovement = static_cast<int>(Act::Noclip); // Forward .. Run
int gameCount = 0;

std::map<std::string, std::string>& saved() { // restoreBinding's keys for cvars not registered yet
    static std::map<std::string, std::string> m;
    return m;
}

} // namespace

const std::vector<BindingDef>& bindingDefs() { return defs(); }

std::vector<Action> registerBindings(const std::vector<BindingDef>& game) {
    std::vector<BindingDef>& l = defs();
    l.clear();
    l.insert(l.end(), std::begin(kEngine), std::begin(kEngine) + kMovement);
    l.insert(l.end(), game.begin(), game.end());
    l.insert(l.end(), std::begin(kEngine) + kMovement, std::end(kEngine));
    gameCount = static_cast<int>(game.size());
    for (const BindingDef& d : l) {
        cvars().add(d.cvar, d.key, std::string(d.editor ? "key (editor): " : "key: ") + d.label);
        if (auto it = saved().find(d.cvar); it != saved().end()) cvars().set(d.cvar, it->second);
    }
    for (const BindingDef& d : game) cvars().find(d.cvar)->engine = false; // the game's own keys, in its half of the command doc
    std::vector<Action> out;
    for (int i = 0; i < gameCount; ++i) out.push_back(kMovement + i);
    return out;
}

void restoreBinding(const std::string& cvar, const std::string& key) {
    saved()[cvar] = key;
    if (cvars().find(cvar)) cvars().set(cvar, key);
}

Action action(Act act) {
    const int a = static_cast<int>(act);
    return a < kMovement ? a : a + gameCount;
}

Key boundKey(Action action) {
    struct Cached {
        const CVar* var = nullptr;
        std::uint64_t mod = ~0ull;
        Key key{};
    };
    static std::array<Cached, 64> cache;
    if (action < 0 || action >= static_cast<int>(defs().size()) || action >= static_cast<int>(cache.size())) return Key{};
    Cached& c = cache[static_cast<std::size_t>(action)];
    if (!c.var) c.var = cvars().find(defs()[static_cast<std::size_t>(action)].cvar);
    if (c.var && c.var->modificationCount != c.mod) {
        c.mod = c.var->modificationCount;
        c.key = keyFromName(c.var->value).value_or(static_cast<Key>(0));
    }
    return c.key;
}

bool held(const Input& in, Action action) {
    const Key k = boundKey(action);
    return static_cast<int>(k) != 0 && in.down(k);
}

bool hit(const Input& in, Action action) {
    const Key k = boundKey(action);
    return static_cast<int>(k) != 0 && in.pressed(k);
}

} // namespace dangine
