#pragma once
// Squadfare's log categories (the source's G_Logger.gd), on the engine log (dangine/log.h).
#include <dangine/log.h>

namespace squadfare {

inline constexpr dangine::log::Channel kMatchLog{"matchstate"};
inline constexpr dangine::log::Channel kGameStateLog{"gamestate"};
inline constexpr dangine::log::Channel kCombatLog{"combat"};
inline constexpr dangine::log::Channel kInteractionsLog{"interactions"};
inline constexpr dangine::log::Channel kHudLog{"hud"}; // the HUD log only
inline constexpr dangine::log::Channel kCalloutLog{"callout"}; // bots saying what they do (agents/brain/bot_callouts.h)

// G_Logger's CATEGORY_MIN_LEVELS and HUD_CATEGORIES: the minimum level of each category, and the
// categories the HUD log shows ("hud" shows there and nowhere else). At start.
void registerSquadfareLogging();

} // namespace squadfare
