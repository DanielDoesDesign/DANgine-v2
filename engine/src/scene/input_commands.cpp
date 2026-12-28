// Input commands (input_commands.h): bindings into commands, commands into each player's actions.
#include <dangine/input_commands.h>

#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/input.h>

#include <array>
#include <format>
#include <vector>

namespace dangine {

namespace {

struct State {
    std::vector<InputCommand> queue, last;
    std::array<ActionState, kMaxPlayers> players;
    std::bitset<kMaxActions> localHeld; // the local bindings as the last gather saw them
    bool registered = false;
};

State& state() {
    static State s;
    return s;
}

// The actions a player's commands carry: the movement keys and the game's (not the editor's or the engine's own).
bool isPlayerBinding(const BindingDef& d) { return !d.editor && !d.engine; }

void registerConsole() {
    State& s = state();
    if (s.registered) return;
    s.registered = true;
    console().addCommand("input_actions", "input_actions: the local player's actions held now and the last tick's commands; the input mode",
                         [](const Console::Args&, std::string& out) {
                             const std::vector<BindingDef>& defs = bindingDefs();
                             const ActionState& a = playerActions(0);
                             out += std::format("input mode: {}{}\nheld:", input().inputMode() == InputMode::Controller ? "controller" : "keyboard",
                                                input().controllerConnected() ? " (a controller is connected)" : "");
                             for (int i = 0; i < static_cast<int>(defs.size()) && i < kMaxActions; ++i)
                                 if (a.held(i)) out += std::string(" ") + defs[static_cast<std::size_t>(i)].cvar;
                             out += "\nlast commands:";
                             for (const InputCommand& c : lastCommands())
                                 out += std::format(" {}{}", c.phase == InputCommand::Phase::Press ? "+" : "-",
                                                    c.action >= 0 && c.action < static_cast<int>(defs.size()) ? defs[static_cast<std::size_t>(c.action)].cvar : "?");
                             out += "\n";
                         });
    watch("input_mode", [] { return input().inputMode() == InputMode::Controller ? 1.0 : 0.0; }, "the last input: 0 keyboard and mouse, 1 controller");
    watch("input_controller", [] { return input().controllerConnected() ? 1.0 : 0.0; }, "1 while a controller is connected");
}

} // namespace

void ActionState::execute(const InputCommand& c) {
    if (c.action < 0 || c.action >= kMaxActions) return;
    const auto i = static_cast<std::size_t>(c.action);
    if (c.phase == InputCommand::Phase::Press) held_[i] = pressed_[i] = true;
    else held_[i] = false;
}

void queueCommand(const InputCommand& c) { state().queue.push_back(c); }

void gatherLocalCommands(const Input& in, std::uint64_t tick) {
    registerConsole();
    State& s = state();
    const std::vector<BindingDef>& defs = bindingDefs();
    for (int a = 0; a < static_cast<int>(defs.size()) && a < kMaxActions; ++a) {
        if (!isPlayerBinding(defs[static_cast<std::size_t>(a)])) continue;
        const auto i = static_cast<std::size_t>(a);
        const bool down = held(in, a), was = s.localHeld[i];
        if (was && hit(in, a)) queueCommand({0, a, InputCommand::Phase::Release, tick}); // let go and pressed again between ticks
        if (down && (!was || hit(in, a))) queueCommand({0, a, InputCommand::Phase::Press, tick});
        else if (!down && was) queueCommand({0, a, InputCommand::Phase::Release, tick});
        s.localHeld[i] = down;
    }
}

void runCommands() {
    State& s = state();
    for (ActionState& p : s.players) p.beginTick();
    s.last.swap(s.queue);
    s.queue.clear();
    for (const InputCommand& c : s.last)
        if (c.player < kMaxPlayers) s.players[c.player].execute(c);
}

const ActionState& playerActions(int player) {
    static const ActionState none;
    return player >= 0 && player < kMaxPlayers ? state().players[static_cast<std::size_t>(player)] : none;
}

std::span<const InputCommand> lastCommands() { return state().last; }

void intentFromActions(const ActionState& actions, PlayerInput& out) {
    const auto axis = [&](Act plus, Act minus) { return (actions.held(plus) ? 1.0f : 0.0f) - (actions.held(minus) ? 1.0f : 0.0f); };
    out.move = {axis(Act::Right, Act::Left), axis(Act::Forward, Act::Back)};
    out.jump = actions.held(Act::Jump);
    out.run = actions.held(Act::Run);
    const std::vector<BindingDef>& defs = bindingDefs();
    for (int a = 0; a < static_cast<int>(defs.size()) && a < kMaxActions; ++a) {
        const char* name = defs[static_cast<std::size_t>(a)].intent;
        if (!name || !*name) continue;
        out.setAction(playerAction(name), actions.held(a), actions.hit(a));
    }
}

} // namespace dangine
