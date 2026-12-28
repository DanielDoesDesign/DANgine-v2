#pragma once
// Squadfare's level format, registered with the engine (dangine::setLevelFiles, levels.h):
// assets/maps/<name>.SFlevel, JSON inside; only the registered kinds load (tile levels).
// Its metadata is LevelMeta.gd's: title, description and the game modes the level supports.
// The studio's Open level dialog shows a level's size from its .tiles sidecar ("flat" without one),
// and New level writes a flat level with one player start.

namespace squadfare {

void registerLevelFormat();

} // namespace squadfare
