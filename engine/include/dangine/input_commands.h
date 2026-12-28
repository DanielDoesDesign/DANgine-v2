#pragma once
// Input commands (docs/design/INPUT.md): a player's bound actions as data, the command pattern.
//
// Each tick, before the game's update, the engine turns the local player's bindings (bindings.h:
// the movement keys and the game's actions, a key or a controller button each) into commands: a
// Press when an action went down, a Release when it let go. Commands queue per player and are then
// executed into that player's ActionState, the player's input object. A remote player's commands
// (later: from the network) go into the same queue.
//
// The player's state reaches what it controls through the intent: intentFromActions fills a
// PlayerInput (move, jump, run, and each action that names an intent action) for the agent the
// player possesses. Things that belong to the player rather than to an agent (its camera) read the
// ActionState itself.
#include <dangine/bindings.h>
#include <dangine/input.h>
#include <dangine/player_controller.h>

#include <bitset>
#include <cstdint>
#include <span>

namespace dangine {

inline constexpr int kMaxPlayers = 8;
inline constexpr int kMaxActions = 64; // bindingDefs() entries a state follows

// One command: what one of a player's actions did this tick. Plain data, so it can be queued,
// recorded or sent.
struct InputCommand {
    enum class Phase : std::uint8_t { Press, Release };
    std::uint8_t player = 0; // 0: the local player
    Action action = -1;      // bindingDefs() index
    Phase phase = Phase::Press;
    std::uint64_t tick = 0;
};

// A player's actions as its commands left them: held, and pressed this tick.
class ActionState {
public:
    void execute(const InputCommand& c); // Press: held and pressed this tick; Release: let go
    void beginTick() { pressed_.reset(); }
    void clear() { held_.reset(), pressed_.reset(); }
    bool held(Action a) const { return a >= 0 && a < kMaxActions && held_[static_cast<std::size_t>(a)]; }
    bool hit(Action a) const { return a >= 0 && a < kMaxActions && pressed_[static_cast<std::size_t>(a)]; }
    bool held(Act a) const { return held(action(a)); }
    bool hit(Act a) const { return hit(action(a)); }

private:
    std::bitset<kMaxActions> held_, pressed_;
};

// Adds a command to its player's queue (run at the next runCommands).
void queueCommand(const InputCommand& c);
// The engine, each tick: the local player's bindings into commands (queued), then every queued
// command executed into its player's ActionState. `tick` stamps the commands.
void gatherLocalCommands(const Input& in, std::uint64_t tick);
void runCommands();
// A player's input object: its actions as its commands left them.
const ActionState& playerActions(int player = 0);
// The commands the last runCommands executed (tests, the console's input_actions; later the network).
std::span<const InputCommand> lastCommands();

// The player's actions as an intent: move from the movement actions (forward, back, left, right),
// jump, run, and each action with an intent name (BindingDef::intent) as that intent action.
void intentFromActions(const ActionState& actions, PlayerInput& out);

} // namespace dangine
