#pragma once
// The build menu (game side, docs/design/ECONOMY.md step 6): assets/ui/panels/build_menu.rml, a bar at the
// bottom centre of the HUD while placing (sf_key_place, not while carrying). A button per kind players
// build (buildings.csv cost above 0) with its cost in team gems; the kind being placed is lit, the ones
// the team cannot afford are greyed. A click picks the kind (Placement::choose); Menu up / Menu down
// (Z, X) cycle it too (placement.cpp). Why the ghost may not build shows over it (Placement::drawReason).
#include <dangine/ui/panel_manager.h>

#include <memory>

namespace dangine {
struct Scene;
}

namespace squadfare {

class Placement;

std::unique_ptr<dangine::ui::Mediator> buildMenuMediator(Placement& placement, dangine::Scene& scene);

} // namespace squadfare
