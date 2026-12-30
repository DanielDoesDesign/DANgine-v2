#pragma once
// The tile editor's brush (plugin.gd): what it paints, the dab itself, undo and save
// (tile_editor.cpp), shared with its panel and ghost (tile_brush_panel.cpp).
#include <dangine/tiles/tile_map.h>

#include <glm/vec2.hpp>

#include <array>
#include <deque>
#include <string>
#include <vector>

namespace dangine {
struct Scene;
class Editor;
class Renderer;
}

namespace squadfare::tile_brush {

namespace tl = dangine::tiles;

enum class Mode { Tileset, Texture, Colour, Height };
inline constexpr const char* kModeNames[] = {"tileset", "texture", "colour", "height"};
inline constexpr const char* kPresetNames[] = {"flat", "peak", "slope", "inner", "outer", "top", "bottom", "middle"};

// One cell of a brush pattern (tile_brush_patterns.json).
struct PatternCell {
    int h = 0, t = 0, r = 0;
};
using Pattern = std::vector<std::vector<PatternCell>>; // [row = x offset][column = z offset]

struct Brush {
    Mode mode = Mode::Tileset;
    int size = 3;       // BrushSize: 1, 3, 5, 7
    int preset = 0;     // TileID
    int rotation = 0;   // TileRotation
    int level = 0;      // brush_height
    int material = 0;   // brush_material_id
    std::array<float, 3> colour{0.3f, 0.8f, 0.3f}; // brush_vertex_color
    bool raise = true;  // height_adjust_direction
    int delta = 1;      // height_adjust_delta (1..3)
    int radius = 3;     // height_adjust_radius (1..10)
};

struct State {
    bool on = false; // Paint tiles
    bool ghost = true; // the brush's result drawn under the cursor
    Brush brush;
    float cooldown = 0.0f;
    bool stroke = false; // the mouse is held: one undo step for the whole stroke
    int dabs = 0;
    int ghostTiles = 0; // tiles the ghost drew last frame (a watch)
    std::deque<tl::TileMap> undo;
    std::vector<std::vector<Pattern>> patterns; // [size][preset]; empty: none
    bool patternsLoaded = false;
    dangine::Scene* scene = nullptr;
};
State& state();

// The brush's tiles round `centre`, in the source's order (x outer, z inner; the circle for Height).
std::vector<glm::ivec2> brushTiles(glm::ivec2 centre);
// The tileset brush's pattern at its size, preset and rotation (empty: one preset everywhere).
Pattern currentPattern();
// What a dab leaves on brushTiles(..)[i], which was `before`.
tl::Tile brushResult(const tl::Tile& before, std::size_t i, const Pattern& pattern);

void pushUndo(const tl::TileMap& map);
void paint(dangine::Scene& scene, glm::ivec2 centre);
bool undoStroke(dangine::Scene& scene);
std::string save(); // "" or why not
// Every tile at once (Fill texture, Fill colour, Reset flat): one undo step.
void everyTile(dangine::Scene& scene, void (*fn)(tl::Tile&, const Brush&));

// The panel (tile_brush_panel.cpp): big buttons, shape icons, texture thumbnails, the preview.
void brushPanel(dangine::Editor& ed);
// The tile painter's editor mode (EditorHooks::modes): Paint tiles on is the editor in this mode.
inline constexpr const char* kPaintMode = "sf_paint_tiles";
// The ghost: the tiles a dab at `centre` would leave, drawn over the level (and the brush's outline).
void drawGhost(const tl::TileMap& map, glm::ivec2 centre);

} // namespace squadfare::tile_brush
