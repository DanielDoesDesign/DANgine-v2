#pragma once
// Interacting (common/interactable.gd, common/interaction_detector.gd, the player's
// player_interaction_system.tscn, Game/UI/Overlays/PromptOverlay.tscn):
//
// - An Interactable: a vertical cylinder (radius, height, centre over the origin) with a prompt.
// - The player's detector: a sphere of 0.46 m, 0.2286 m over the feet. The interactables it overlaps
//   are candidates. The closest (by its centre) takes the focus, unless it is the one used last:
//   that one waits until the player has left it.
// - The focused one shows its prompt over its PromptOverlayPosition (`promptLift`) on the screen
//   layer: 14-texel text, centred, scaled with the zoom like the other overlays.
// - The interact key (sf_key_interact, E) uses it: its `action` runs and the focus drops.
//
// The only interactable in the port is the Inventory Station: its action is the loadout screen
// (Screens/InventoryStation), not ported yet; it says so in the log. The bike's "ride" action is
// LevelState's (vehicles/bike.h); the portal is out of the port.
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <functional>
#include <string>

namespace squadfare {

struct Interactable {
    std::string prompt = "Interact"; // prompt_text
    float radius = 0.5f, height = 1.0f, centre = 0.5f; // the area's cylinder: its middle over the origin
    float promptLift = 0.0f;         // the PromptOverlayPosition marker over the origin
    std::string action;              // what interacting does: "station" (the loadout screen)
};

class Interaction {
public:
    // The interact binding is game_keys.h's; watches sf_interact_focus (the focused entity, -1 none),
    // sf_interactions (uses so far); the command sf_interact (use the focus, as E).
    void init(dangine::Scene& scene);
    // Once a tick, the player's detector and the key.
    void update(dangine::Scene& scene, bool keyAllowed);
    // The focused one's prompt, on the screen layer.
    void drawPrompt(const dangine::Canvas2D& r, dangine::Scene& scene, const dangine::pixelcam::PixelCamera& camera) const;

    // What an action does (the game sets "station").
    std::function<void(dangine::Scene&, dangine::EntityId what, const std::string& action)> onAction;

private:
    void use(dangine::Scene& scene);

    dangine::EntityId focus_ = dangine::kNoEntity, last_ = dangine::kNoEntity;
    int uses_ = 0;
    dangine::Scene* scene_ = nullptr;
};

} // namespace squadfare
