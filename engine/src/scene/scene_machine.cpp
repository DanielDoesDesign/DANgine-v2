#include <dangine/scene_machine.h>

#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/levels.h>
#include <dangine/log.h>
#include <dangine/scene.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace dangine {

SceneMachine::SceneMachine() = default;

SceneMachine::~SceneMachine() { leaveAll(); }

void SceneMachine::leaveAll() {
    while (!running_.empty()) leaveTop(); // every state exits before its scene goes
}

bool SceneMachine::add(SceneStateKind kind) {
    if (kind.name.empty() || !kind.make) return false;
    for (auto& k : kinds_)
        if (k->name == kind.name) {
            *k = std::move(kind);
            return true;
        }
    kinds_.push_back(std::make_unique<SceneStateKind>(std::move(kind)));
    return true;
}

bool SceneMachine::has(std::string_view name) const { return find(name) != nullptr; }

void SceneMachine::allow(std::string_view from, std::vector<std::string> to) {
    for (auto& [name, list] : allows_)
        if (name == from) {
            list = std::move(to);
            return;
        }
    allows_.emplace_back(std::string(from), std::move(to));
}

const SceneStateKind* SceneMachine::find(std::string_view name) const {
    for (const auto& k : kinds_)
        if (k->name == name) return k.get();
    return nullptr;
}

bool SceneMachine::allowed(std::string_view from, std::string_view to) const {
    if (from.empty()) return true; // the first state: anything
    for (const auto& [name, list] : allows_)
        if (name == from) return std::find(list.begin(), list.end(), to) != list.end();
    return true; // lists none: any
}

bool SceneMachine::go(std::string_view name) {
    if (!find(name)) {
        log::warn("scenes: no state '{}'", name);
        return false;
    }
    if (!allowed(current(), name)) {
        log::warn("scenes: '{}' may not go to '{}'", current(), name);
        return false;
    }
    pending_ = std::string(name);
    return true;
}

void SceneMachine::leaveTop() {
    Running& top = running_.back();
    if (Scene* s = sceneAt(running_.size() - 1)) top.state->exit(*s);
    // Its level freed while the state still lives (the level's hooks may reach it): background jobs
    // dropped, meshes and textures freed.
    if (top.scene) unloadLevel(*top.scene);
    if (top.registered) top.registered->undo(); // its commands and watches capture it or its scene
    running_.pop_back(); // the state, then its scene if it owns one
}

bool SceneMachine::apply() {
    bool any = false;
    for (int i = 0; i < 8 && applyOne(); ++i) any = true; // a state's enter may ask for the next (level -> loading)
    return any;
}

bool SceneMachine::drawsScene() const {
    if (running_.empty()) return false;
    size_t first = running_.size() - 1; // the lowest state drawn: is it a scene's own (not a cover over one)?
    while (first > 0 && running_[first].state->drawsBelow()) --first;
    return running_[first].scene != nullptr;
}

bool SceneMachine::applyOne() {
    if (pending_.empty()) return false;
    const SceneStateKind* next = find(pending_);
    pending_.clear();
    if (!next || !allowed(current(), next->name)) return false; // removed or changed since asked

    // Back from a state on top to the one beneath it: that one resumes as it was.
    if (running_.size() >= 2 && running_.back().kind->over && running_[running_.size() - 2].kind == next) {
        leaveTop();
        return true;
    }
    Running r{next, nullptr, next->make()}; // made first: a factory that fails leaves all as it was
    if (!r.state) {
        log::warn("scenes: state '{}' made nothing", next->name);
        return false;
    }
    if (!next->over)
        while (!running_.empty()) leaveTop(); // everything running is left, top first
    if (next->ownsScene) {
        r.scene = std::make_unique<Scene>();
        if (prepare) prepare(*r.scene);
    }
    running_.push_back(std::move(r));
    if (Scene* s = sceneAt(running_.size() - 1)) {
        // What enter registers (commands, watches) goes when the state is left (console.h).
        running_.back().registered = std::make_unique<RegistrationScope>();
        RegistrationScope* const outer = std::exchange(currentRegistrationScope(), running_.back().registered.get());
        running_.back().state->enter(*s);
        currentRegistrationScope() = outer;
    }
    return true;
}

void SceneMachine::update(float dt) {
    for (size_t i = running_.size(); i-- > 0;) {
        if (Scene* s = sceneAt(i)) running_[i].state->update(*s, dt);
        if (!running_[i].state->updatesBelow()) break;
    }
}

void SceneMachine::imgui() {
    if (Scene* s = currentScene()) running_.back().state->imgui(*s);
}

bool SceneMachine::onEscape() {
    Scene* s = currentScene();
    return s && running_.back().state->onEscape(*s);
}

void SceneMachine::render(SceneFrame& frame) {
    if (running_.empty()) return;
    size_t first = running_.size() - 1; // the lowest state drawn
    while (first > 0 && running_[first].state->drawsBelow()) --first;
    size_t heard = running_.size() - 1; // the lowest state that reads input
    while (heard > 0 && running_[heard].state->inputBelow()) --heard;
    Input& in = input();
    const bool wasMuted = in.muted();
    for (size_t i = first; i < running_.size(); ++i) {
        frame.input = i >= heard;
        in.setMuted(wasMuted || !frame.input);
        if (Scene* s = sceneAt(i)) running_[i].state->render(*s, frame);
    }
    in.setMuted(wasMuted);
    frame.input = true;
}

const std::string& SceneMachine::current() const {
    static const std::string kNone;
    return running_.empty() ? kNone : running_.back().kind->name;
}

Scene* SceneMachine::sceneAt(size_t index) const {
    for (size_t i = index + 1; i-- > 0;)
        if (running_[i].scene) return running_[i].scene.get();
    return nullptr;
}

Scene* SceneMachine::currentScene() const { return running_.empty() ? nullptr : sceneAt(running_.size() - 1); }

std::vector<std::string> SceneMachine::running() const {
    std::vector<std::string> out;
    for (const Running& r : running_) out.push_back(r.kind->name);
    return out;
}

namespace {
SceneMachine* g_commandsMachine = nullptr;
std::function<Scene*()> g_activeScene; // setActiveSceneSource
} // namespace

Scene* activeScene() { return g_activeScene ? g_activeScene() : nullptr; }
void setActiveSceneSource(std::function<Scene*()> source) { g_activeScene = std::move(source); }

Scene* activeSceneOr(std::string& out) {
    Scene* s = activeScene();
    if (!s) out += "no scene is running\n";
    return s;
}

void registerSceneMachineCommands(SceneMachine& machine) {
    const bool first = g_commandsMachine == nullptr;
    g_commandsMachine = &machine;
    if (!first) return;
    addStatus("scene", [] {
        nlohmann::json j;
        if (g_commandsMachine) {
            j["states"] = g_commandsMachine->running();
            if (!g_commandsMachine->pending().empty()) j["going_to"] = g_commandsMachine->pending();
        }
        if (const Scene* s = activeScene()) {
            j["level"] = s->world.name;
            j["title"] = s->world.title;
            j["entities"] = s->registry.entities().size();
            j["load_ms"] = std::round(s->loadStats.totalMs);
            if (s->playerEntity != kNoEntity)
                if (const Transform* t = s->registry.get<Transform>(s->playerEntity))
                    j["player"] = {{"entity", s->playerEntity},
                                   {"position", {std::round(static_cast<double>(t->position.x) * 100.0) / 100.0,
                                                 std::round(static_cast<double>(t->position.y) * 100.0) / 100.0,
                                                 std::round(static_cast<double>(t->position.z) * 100.0) / 100.0}},
                                   {"yaw", std::round(static_cast<double>(t->yawDeg))}};
        } else j["level"] = nullptr;
        return j;
    });
    console().addCommand("scenes", "scenes: the scene state machine's running states (bottom first) and any request",
                         [](const Console::Args&, std::string& out) {
        if (!g_commandsMachine) return void(out += "no scene machine\n");
        const std::vector<std::string> states = g_commandsMachine->running();
        if (states.empty()) out += "(none)";
        for (size_t i = 0; i < states.size(); ++i) out += (i ? " > " : "") + states[i];
        if (!g_commandsMachine->pending().empty()) out += " (going to " + g_commandsMachine->pending() + ")";
        out += "\n";
    });
    console().addCommand("scene_go", "scene_go <state>: ask the scene state machine for a transition", [](const Console::Args& a, std::string& out) {
        if (!g_commandsMachine || a.size() < 2) return void(out += "usage: scene_go <state>\n");
        out += (g_commandsMachine->go(a[1]) ? "going to " : "refused: ") + a[1] + "\n";
    });
}

} // namespace dangine
