#include "game_types/game_type.h"

#include <dangine/cvar.h>

namespace squadfare {

GameTypeId currentGameType() {
    const dangine::CVar* v = dangine::cvars().find("sf_game_type");
    const std::string mode = v ? v->value : "free";
    if (mode == "war") return GameTypeId::War;
    if (mode == "ctf") return GameTypeId::Ctf;
    if (mode == "deathmatch") return GameTypeId::Deathmatch;
    if (mode == "none") return GameTypeId::None;
    return GameTypeId::FreeRoam;
}

} // namespace squadfare
