// Squadfare's log categories (logging.h), copied from the source's G_Logger.gd.
#include "common/logging.h"

namespace squadfare {

void registerSquadfareLogging() {
    namespace lg = dangine::log;
    using L = lg::Level;
    // CATEGORY_MIN_LEVELS ("spam during spawn: raise to WARNING unless investigating").
    const std::pair<const char*, L> minLevels[] = {
        {"general", L::Info},     {"gameplay", L::Info},      {"matchstate", L::Info},     {"gamestate", L::Info},
        {"combat", L::Info},      {"interactions", L::Info},  {"occupancy", L::Warn},      {"hud", L::Debug},
        {"ui", L::Info},          {"performance", L::Info},   {"camera", L::Info},         {"world", L::Info},
        {"Agent", L::Debug},      {"SpriteManager", L::Warn}, {"VisualSystem", L::Debug},  {"MovementSystem", L::Debug},
        {"AimController", L::Debug}, {"shadow", L::Warn},     {"ai", L::Warn},             {"pathfinding", L::Warn},
        {"input_trace", L::Debug}, {"callout", L::Info},
    };
    for (const auto& [name, min] : minLevels) lg::setCategoryLevel(name, min);
    // HUD_CATEGORIES: only these reach the HUD log.
    for (const char* name : {"combat", "interactions", "matchstate", "gamestate", "hud", "callout"}) lg::setOutputCategory(lg::Output::Hud, name, true);
    // Every hit (the combat module's "damage" lines, about their target): kept for `log about <id>`
    // and engine_log, out of the terminal.
    lg::setOutputCategory(lg::Output::Stdout, "damage", false);
    // "hud" is HUD-only.
    for (lg::Output o : {lg::Output::Console, lg::Output::Stdout, lg::Output::File}) lg::setOutputCategory(o, "hud", false);
}

} // namespace squadfare
