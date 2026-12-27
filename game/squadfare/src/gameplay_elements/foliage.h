#pragma once
// The maps' foliage (Env/Foliage in Riverlands, the sprite row in Zoo): the source's Sprite3D nodes,
// exported as level entries {"type": "sprite", "texture": "res://Assets/sprites/foliage/<file>.png"}.
//
// Each is the engine's camera-facing billboard (SpriteVisual, SpriteFacing::Camera, as billboard = 1),
// its texture from assets/sprites/foliage/ at the source's pixel_size (0.05 m a pixel; the entry's
// "pixel_size" otherwise), centred on its point like a Sprite3D and raised by the entry's "offset"
// (pixels, Riverlands' trees [0, 40]). Nearest filtering, as texture_filter = 0. No collision: the
// source's sprites have none.
#include <dangine/scene.h>

namespace squadfare {

// The prefab "sprite", chained onto the prefab hooks.
void registerFoliage(dangine::Scene& scene);

} // namespace squadfare
