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
    {.cvar = "bind_forward", .label = "Move forward", .key = "W", .pad = "Pad LS Up"},
    {.cvar = "bind_back", .label = "Move back", .key = "S", .pad = "Pad LS Down"},
    {.cvar = "bind_left", .label = "Strafe left", .key = "A", .pad = "Pad LS Left"},
    {.cvar = "bind_right", .label = "Strafe right", .key = "D", .pad = "Pad LS Right"},
    {.cvar = "bind_jump", .label = "Jump", .key = "Space", .pad = "Pad South"},
    {.cvar = "bind_run", .label = "Run", .key = "Left Shift", .pad = "Pad L3"},
    {"bind_noclip", "Noclip: the player flies through walls", "N", true},
    {"bind_fly_up", "Fly up (noclip, the fly camera)", "Space", true},
    {"bind_down", "Fly down (noclip, the fly camera)", "C", true},
    {"bind_edit", "Quick Edit", "F4", false, true},
    {"bind_nudge", "Hold to nudge the selection (WASD, Space / C)", "Left Alt", true},
    {"bind_gizmo_move", "Gizmo: move", "T", true},
    {"bind_gizmo_rotate", "Gizmo: rotate", "Y", true},
    {"bind_gizmo_scale", "Gizmo: scale", "U", true},
    {"bind_rotate_left", "Rotate left: what is being placed (the ghost, the tile brush), else the selection", "R", true},
    {"bind_fly", "Editor 3D view: fly, and back to its home camera (the game's view or iso)", "F5", true},
    {"bind_studio", "Open the studio: the game stops, the level opens as from its file", "F10", false, true},
    {"bind_overlay", "Debug overlay", "F1", false, true},
    {"bind_engine_menu", "Engine menu", "F12", false, true},
};
constexpr int kMovement = static_cast<int>(Act::Noclip); // Forward .. Run
static_assert(std::size(kEngine) == static_cast<std::size_t>(Act::EngineMenu) + 1, "kEngine follows Act");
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
        if (auto it = saved().find(d.cvar); it != saved().end() && !d.engine) cvars().set(d.cvar, it->second); // the engine's: engine_settings.json
        if (d.editor || d.engine) continue;
        const std::string pad = padCvar(d); // the controller column
        cvars().add(pad, d.pad, std::string("controller button: ") + d.label);
        if (auto it = saved().find(pad); it != saved().end()) cvars().set(pad, it->second);
    }
    for (const BindingDef& d : game) {
        cvars().find(d.cvar)->engine = false; // the game's own keys, in its half of the command doc
        cvars().find(padCvar(d))->engine = false;
    }
    std::vector<Action> out;
    for (int i = 0; i < gameCount; ++i) out.push_back(kMovement + i);
    return out;
}

void restoreBinding(const std::string& cvar, const std::string& key) {
    saved()[cvar] = key;
    if (cvars().find(cvar)) cvars().set(cvar, key);
}

std::vector<BindingDef> engineBindings() {
    std::vector<BindingDef> out;
    for (const BindingDef& d : kEngine)
        if (d.engine) out.push_back(d);
    return out;
}

void registerEngineBindings() {
    for (const BindingDef& d : kEngine)
        if (d.engine) cvars().add(d.cvar, d.key, std::string("key (engine): ") + d.label);
}

bool isEngineBinding(std::string_view cvar) {
    for (const BindingDef& d : kEngine)
        if (d.engine && cvar == d.cvar) return true;
    return false;
}

Key boundKey(Act act) {
    struct Cached {
        const CVar* var = nullptr;
        std::uint64_t mod = ~0ull;
        Key key{};
    };
    static std::array<Cached, std::size(kEngine)> cache;
    const auto i = static_cast<std::size_t>(act);
    if (i >= cache.size()) return Key{};
    if (!kEngine[i].engine) return boundKey(action(act));
    Cached& c = cache[i];
    if (!c.var) c.var = cvars().find(kEngine[i].cvar);
    if (!c.var) {
        registerEngineBindings();
        c.var = cvars().find(kEngine[i].cvar);
    }
    if (c.var->modificationCount != c.mod) {
        c.mod = c.var->modificationCount;
        c.key = keyFromName(c.var->value).value_or(act == Act::EngineMenu ? Key::F12 : static_cast<Key>(0));
    }
    return c.key;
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
    static std::uint64_t built = ~0ull; // registerBindings may rebuild the list: the cache follows
    if (built != defs().size()) cache = {}, built = defs().size();
    if (action < 0 || action >= static_cast<int>(defs().size()) || action >= static_cast<int>(cache.size())) return Key{};
    Cached& c = cache[static_cast<std::size_t>(action)];
    if (!c.var) c.var = cvars().find(defs()[static_cast<std::size_t>(action)].cvar);
    if (c.var && c.var->modificationCount != c.mod) {
        c.mod = c.var->modificationCount;
        c.key = keyFromName(c.var->value).value_or(static_cast<Key>(0));
    }
    return c.key;
}

std::string padCvar(const BindingDef& d) { return std::string(d.cvar) + "_pad"; }

Key boundPad(Action action) {
    struct Cached {
        const CVar* var = nullptr;
        std::uint64_t mod = ~0ull;
        Key key{};
    };
    static std::array<Cached, 64> cache;
    static std::uint64_t built = ~0ull; // registerBindings may rebuild the list: the cache follows
    if (built != defs().size()) cache = {}, built = defs().size();
    if (action < 0 || action >= static_cast<int>(defs().size()) || action >= static_cast<int>(cache.size())) return Key{};
    Cached& c = cache[static_cast<std::size_t>(action)];
    if (!c.var) c.var = cvars().find(padCvar(defs()[static_cast<std::size_t>(action)]));
    if (!c.var) return Key{};
    if (c.var->modificationCount != c.mod) {
        c.mod = c.var->modificationCount;
        const std::optional<Key> k = keyFromName(c.var->value);
        c.key = k && isPadKey(*k) ? *k : Key{};
    }
    return c.key;
}

std::string bindingLabel(Action action) {
    const Key pad = boundPad(action);
    if (static_cast<int>(pad) != 0 && input().inputMode() == InputMode::Controller) return keyName(pad);
    const Key key = boundKey(action);
    return static_cast<int>(key) != 0 ? keyName(key) : std::string("(none)");
}

bool held(const Input& in, Action action) {
    const Key k = boundKey(action), p = boundPad(action);
    return (static_cast<int>(k) != 0 && in.down(k)) || (static_cast<int>(p) != 0 && in.down(p));
}

bool hit(const Input& in, Action action) {
    const Key k = boundKey(action), p = boundPad(action);
    return (static_cast<int>(k) != 0 && in.pressed(k)) || (static_cast<int>(p) != 0 && in.pressed(p));
}

} // namespace dangine
