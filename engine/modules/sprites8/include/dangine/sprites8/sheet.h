#pragma once
// A character sheet: one atlas image of equal cells, a row per action and direction, and the JSON
// that tools/sprites/pack_sprites.py writes next to it:
//
//   { "image": "male_adventurer.png", "cell": [48, 64], "pivot": [24, 44], "pixelsPerMetre": 64,
//     "actions": { "idle": { "fps": 5, "loop": true,
//                            "clips": { "down": { "row": 0, "frames": 8 }, "up_left": { ... } } } } }
//
// `pivot` is the feet in cell pixels from the cell's top-left: they stand on the entity's position.
#include <dangine/renderer.h>
#include <dangine/sprites8/direction.h>

#include <nlohmann/json_fwd.hpp>

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace dangine::sprites8 {

// One direction of an action: its row in the atlas and how many frames it has from the left.
struct Clip {
    int row = -1; // -1: the sheet has no such direction
    int frames = 0;
};

struct Action {
    std::string name; // "idle", "walk", "run", "death"
    float fps = 8.0f;
    bool loop = true; // false: plays once and holds its last frame (death)
    std::array<Clip, kDirs> clips{};
    std::uint8_t available() const; // the directions it has (dirBit)
};

struct Sheet {
    TextureHandle texture = 0;
    int width = 0, height = 0;           // the atlas in pixels
    int cellWidth = 0, cellHeight = 0;   // one frame
    float pivotX = 0.0f, pivotY = 0.0f;  // the feet, cell pixels from the top-left
    float pixelsPerMetre = 64.0f;
    std::vector<Action> actions;

    const Action* find(std::string_view action) const; // nullptr if missing
    glm::vec4 uv(int row, int frame) const;            // (u0, v0, u1, v1) of one cell
    glm::vec2 size() const;                            // a cell in metres
    float lift() const;                                // metres from the cell's bottom edge up to the feet (negative)
};

// Reads a sheet's JSON (not the image: width and height must be given, from the image). Returns
// false and says why in `error` if something is missing or does not fit the atlas.
bool parseSheet(const nlohmann::json& doc, int atlasWidth, int atlasHeight, Sheet& out, std::string* error = nullptr);

// The sheet at `jsonPath` (relative to the executable) with its image (relative to the JSON),
// loaded once and kept for the program's life. nullptr if it is missing or broken (logged).
const Sheet* loadSheet(Renderer& renderer, const std::string& jsonPath);

// The first of `jsonPaths` that loads (the real sheets when present, else a placeholder).
const Sheet* loadFirstSheet(Renderer& renderer, const std::vector<std::string>& jsonPaths);

} // namespace dangine::sprites8
