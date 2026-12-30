// The tile editor's panel and ghost (tile_brush.h): big buttons for everything, the shapes drawn as
// little iso tiles, the textures as atlas thumbnails, a large preview of what a dab leaves, and the
// same result drawn over the level under the cursor.
#include "editor/tile_brush.h"

#include <dangine/bindings.h>
#include <dangine/draw.h>
#include <dangine/editor/editor.h>
#include <dangine/input.h>
#include <dangine/log.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>
#include <dangine/tiles/tile_level.h>
#include <dangine/tiles/tile_mesh.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>

namespace squadfare::tile_brush {

using namespace dangine;

namespace {

const ImU32 kAccent = IM_COL32(70, 140, 230, 255);

// A button that shows as chosen; `size` 0 fills the row.
bool bigButton(const char* label, bool chosen, ImVec2 size) {
    if (chosen) {
        ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(90, 160, 245, 255));
    }
    const bool hit = ImGui::Button(label, size);
    if (chosen) ImGui::PopStyleColor(2);
    return hit;
}

// `n` equal buttons across the row, their height `h`.
ImVec2 rowCell(int n, float h) {
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    return {(ImGui::GetContentRegionAvail().x - gap * static_cast<float>(n - 1)) / static_cast<float>(n), h};
}

// How many of `want` buttons go on a row: all when each can be `minEm` font sizes wide, else half.
int across(int want, float minEm) {
    const float room = ImGui::GetContentRegionAvail().x;
    return room >= want * minEm * ImGui::GetFontSize() ? want : std::max(1, want / 2);
}

// A tile to draw in a little iso view: where, and what it is.
struct IsoTile {
    int x = 0, z = 0;
    tl::Tile tile;
};

glm::vec3 cornerPoint(const IsoTile& t, int i, const tl::TileCorners& c) {
    static const float kX[] = {0, 1, 1, 0}, kZ[] = {0, 0, 1, 1};
    return {t.x + kX[i], t.tile.level * tl::kStepHeight + c.corner[static_cast<std::size_t>(i)] * tl::kStepHeight * 0.5f, t.z + kZ[i]};
}

// Tiles drawn as the level shows them, in a box: an iso view, the tops as fans (shaded by their
// slope) or textured from the atlas, the sides down to the lowest level.
void drawIso(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::vector<IsoTile>& tiles, const tl::TileMaterials* mats, ImTextureID atlas) {
    if (tiles.empty()) return;
    int lo = tiles[0].tile.level;
    glm::vec2 mn(1e9f), mx(-1e9f);
    auto proj = [](const glm::vec3& p) { return glm::vec2((p.x - p.z) * 0.866f, (p.x + p.z) * 0.5f - p.y * 1.0f); };
    for (const IsoTile& t : tiles) lo = std::min(lo, static_cast<int>(t.tile.level));
    const float base = lo * tl::kStepHeight - 0.25f;
    for (const IsoTile& t : tiles) {
        const tl::TileCorners c = tl::presetCorners(t.tile.preset, t.tile.rotation);
        for (int i = 0; i < 4; ++i) {
            const glm::vec3 p = cornerPoint(t, i, c);
            for (const glm::vec2 q : {proj(p), proj({p.x, base, p.z})}) mn = glm::min(mn, q), mx = glm::max(mx, q);
        }
    }
    const float scale = std::min((b.x - a.x) / std::max(mx.x - mn.x, 0.01f), (b.y - a.y) / std::max(mx.y - mn.y, 0.01f)) * 0.9f;
    const ImVec2 off(a.x + ((b.x - a.x) - (mx.x - mn.x) * scale) * 0.5f, a.y + ((b.y - a.y) - (mx.y - mn.y) * scale) * 0.5f);
    auto scr = [&](const glm::vec3& p) {
        const glm::vec2 q = proj(p);
        return ImVec2(off.x + (q.x - mn.x) * scale, off.y + (q.y - mn.y) * scale);
    };
    std::vector<IsoTile> order = tiles; // back to front
    std::sort(order.begin(), order.end(), [](const IsoTile& l, const IsoTile& r) { return l.x + l.z < r.x + r.z; });
    const glm::vec3 sun = glm::normalize(glm::vec3(-0.4f, 1.0f, -0.6f));
    for (const IsoTile& t : order) {
        const tl::TileCorners c = tl::presetCorners(t.tile.preset, t.tile.rotation);
        glm::vec3 p[4];
        for (int i = 0; i < 4; ++i) p[i] = cornerPoint(t, i, c);
        const glm::vec3 mid(t.x + 0.5f, t.tile.level * tl::kStepHeight + c.middle * tl::kStepHeight * 0.5f, t.z + 0.5f);
        // The two sides facing the viewer: x + 1 (TR, BR) and z + 1 (BR, BL).
        for (const auto [i, j, shade] : {std::tuple{1, 2, 0.55f}, std::tuple{2, 3, 0.7f}}) {
            const glm::vec3 pi = p[i], pj = p[j];
            const ImVec2 q[4] = {scr(pi), scr(pj), scr({pj.x, base, pj.z}), scr({pi.x, base, pi.z})};
            dl->AddQuadFilled(q[0], q[1], q[2], q[3], ImGui::ColorConvertFloat4ToU32({0.67f * shade, 0.44f * shade, 0.1f * shade, 1.0f}));
        }
        const int layer = mats ? mats->layerOf(t.tile.material) : 0;
        if (layer > 0 && atlas && mats) { // the atlas cell over the top (the fan's middle point aside)
            const float cw = 1.0f / mats->columns, ch = 1.0f / mats->rows;
            const float u = (layer % mats->columns) * cw, v = (layer / mats->columns) * ch;
            dl->AddImageQuad(atlas, scr(p[0]), scr(p[1]), scr(p[2]), scr(p[3]), {u, v}, {u + cw, v}, {u + cw, v + ch}, {u, v + ch});
        } else {
            const glm::vec3 base3(t.tile.color[0] / 255.0f, t.tile.color[1] / 255.0f, t.tile.color[2] / 255.0f);
            for (int i = 0; i < 4; ++i) { // the fan's four triangles, each lit by its slope
                const glm::vec3 n = glm::normalize(glm::cross(p[(i + 1) % 4] - mid, p[i] - mid));
                const float k = 0.55f + 0.45f * std::max(0.0f, glm::dot(n.y < 0 ? -n : n, sun));
                const glm::vec3 col = glm::min(base3 * k * 1.1f, glm::vec3(1.0f));
                dl->AddTriangleFilled(scr(mid), scr(p[i]), scr(p[(i + 1) % 4]), ImGui::ColorConvertFloat4ToU32({col.r, col.g, col.b, 1.0f}));
            }
        }
        for (int i = 0; i < 4; ++i) dl->AddLine(scr(p[i]), scr(p[(i + 1) % 4]), IM_COL32(0, 0, 0, 140));
        if (c.middle != c.corner[0] || c.corner[0] != c.corner[2]) // the creases, where it is not flat
            for (int i = 0; i < 4; ++i) dl->AddLine(scr(mid), scr(p[i]), IM_COL32(0, 0, 0, 70));
    }
}

IsoTile flatTile(int x, int z) {
    IsoTile t{x, z, {}};
    t.tile.color = {170, 200, 150};
    return t;
}

// A button with one tile's shape on it (preset at a rotation) and a caption.
bool shapeButton(const char* id, int preset, int rotation, bool chosen, ImVec2 size, const char* caption) {
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool hit = bigButton(id, chosen, size);
    IsoTile t = flatTile(0, 0);
    t.tile.preset = static_cast<std::uint8_t>(preset), t.tile.rotation = static_cast<std::uint8_t>(rotation);
    const float cap = ImGui::GetFontSize() * 1.2f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    drawIso(dl, {a.x + 4, a.y + 4}, {a.x + size.x - 4, a.y + size.y - cap}, {t}, nullptr, 0);
    const ImVec2 ts = ImGui::CalcTextSize(caption);
    dl->AddText({a.x + (size.x - ts.x) * 0.5f, a.y + size.y - cap}, IM_COL32(255, 255, 255, 230), caption);
    return hit;
}

// The brush applied to flat ground (or the level under the cursor's tile, when there is one).
std::vector<IsoTile> previewTiles() {
    const Brush& b = state().brush;
    const Pattern pattern = currentPattern();
    std::vector<IsoTile> out;
    const std::vector<glm::ivec2> tiles = brushTiles({0, 0});
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        IsoTile t = flatTile(tiles[i].x, tiles[i].y);
        if (b.mode == Mode::Height) t.tile.level = 2; // something to raise and lower
        t.tile = brushResult(t.tile, i, pattern);
        out.push_back(t);
    }
    return out;
}

void sizeButtons(const char* label) {
    Brush& b = state().brush;
    ImGui::TextUnformatted(label);
    const int n = across(4, 4.0f);
    const ImVec2 cell = rowCell(n, ImGui::GetFontSize() * 2.4f);
    for (int s = 1; s <= 7; s += 2) {
        if ((s / 2) % n) ImGui::SameLine();
        if (bigButton(std::format("{} x {}##size", s, s).c_str(), b.size == s, cell)) b.size = s;
    }
}

void tilesetControls() {
    Brush& b = state().brush;
    const float em = ImGui::GetFontSize();
    sizeButtons("Brush size");
    ImGui::SeparatorText("Shape (Q / E)");
    const int n = across(4, 4.5f);
    const ImVec2 cell = rowCell(n, em * 5.0f);
    for (int p = 0; p < tl::kPresetCount; ++p) {
        if (p % n) ImGui::SameLine();
        if (shapeButton(std::format("##preset{}", p).c_str(), p, b.rotation, b.preset == p, cell, kPresetNames[p])) b.preset = p;
    }
    ImGui::SeparatorText("Rotation");
    const std::string key = keyName(boundKey(Act::RotateLeft)); // bind_rotate_left: Editor controls
    if (ImGui::Button(std::format("Rotate left ({})##rotl", key).c_str(), rowCell(1, em * 2.0f))) b.rotation = (b.rotation + 3) % 4;
    ImGui::SetItemTooltip("A quarter turn anticlockwise (Shift+%s the other way); now %d degrees", key.c_str(), b.rotation * 90);
    ImGui::SeparatorText("Level (W / S)");
    // The value gets its own row when the three would not fit; then - and + share the next.
    const int n3 = across(3, 4.0f) < 3 ? 2 : 3;
    const ImVec2 cellL = rowCell(n3, em * 2.6f);
    auto value = [&] {
        ImGui::Button(std::format("{}  ({:.1f} m)##levelv", b.level, b.level * tl::kStepHeight).c_str(), n3 == 3 ? cellL : rowCell(1, em * 2.6f));
        if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) b.level += ImGui::GetIO().MouseWheel > 0 ? 1 : -1;
        ImGui::SetItemTooltip("The wheel changes it too");
    };
    if (n3 == 2) value();
    if (ImGui::Button("-##level", cellL)) --b.level;
    ImGui::SameLine();
    if (n3 == 3) value(), ImGui::SameLine();
    if (ImGui::Button("+##level", cellL)) ++b.level;
}

void textureControls(Scene& scene) {
    Brush& b = state().brush;
    const float em = ImGui::GetFontSize();
    sizeButtons("Brush size");
    ImGui::SeparatorText("Texture");
    const tl::TileMaterials* mats = tl::currentTileMaterials();
    const TextureHandle atlas = tl::currentTileAtlas();
    const ImTextureID atlasId = static_cast<ImTextureID>(atlas && scene.renderer ? scene.renderer->imguiTexture(atlas) : 0);
    const int count = mats ? static_cast<int>(mats->layers.size()) : 0;
    if (!mats || !atlasId) ImGui::TextDisabled("This level's materials have no atlas: only the vertex colour.");
    const float gap = ImGui::GetStyle().ItemSpacing.x, room = ImGui::GetContentRegionAvail().x;
    const int perRow = std::max(3, static_cast<int>((room + gap) / (em * 4.6f + gap))); // at least three across
    const float thumb = (room - gap * static_cast<float>(perRow - 1)) / static_cast<float>(perRow);
    for (int id = 0; id < std::max(count, 1); ++id) {
        if (id % perRow) ImGui::SameLine();
        ImGui::PushID(id);
        const ImVec2 a = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##mat", {thumb, thumb})) b.material = id;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const int layer = mats ? mats->layerOf(id) : 0;
        if (layer > 0 && atlasId) {
            const float cw = 1.0f / mats->columns, ch = 1.0f / mats->rows;
            const float u = (layer % mats->columns) * cw, v = (layer / mats->columns) * ch;
            dl->AddImage(atlasId, {a.x + 3, a.y + 3}, {a.x + thumb - 3, a.y + thumb - 3}, {u, v}, {u + cw, v + ch});
        } else {
            dl->AddRectFilled({a.x + 3, a.y + 3}, {a.x + thumb - 3, a.y + thumb - 3}, IM_COL32(120, 150, 110, 255));
            dl->AddText({a.x + 8, a.y + thumb * 0.35f}, IM_COL32(255, 255, 255, 230), "colour");
        }
        dl->AddText({a.x + 6, a.y + 4}, IM_COL32(255, 255, 255, 220), std::to_string(id).c_str());
        if (b.material == id) dl->AddRect(a, {a.x + thumb, a.y + thumb}, kAccent, 3.0f, 0, 4.0f);
        else if (ImGui::IsItemHovered()) dl->AddRect(a, {a.x + thumb, a.y + thumb}, IM_COL32(255, 255, 255, 160), 3.0f, 0, 2.0f);
        ImGui::SetItemTooltip("%s", id == 0 ? "material 0: the tile's vertex colour" : std::format("material {} (atlas cell {})", id, layer).c_str());
        ImGui::PopID();
    }
    if (bigButton("Fill the whole level with this texture", false, rowCell(1, em * 2.2f)))
        everyTile(scene, [](tl::Tile& t, const Brush& br) { t.material = static_cast<std::uint8_t>(br.material); });
}

void colourControls(Scene& scene) {
    Brush& b = state().brush;
    const float em = ImGui::GetFontSize();
    sizeButtons("Brush size");
    ImGui::SeparatorText("Colour");
    static const std::array<float, 3> kSwatches[] = {{0.3f, 0.8f, 0.3f}, {0.2f, 0.55f, 0.2f}, {0.55f, 0.45f, 0.3f}, {0.75f, 0.68f, 0.5f},
                                                     {0.5f, 0.5f, 0.52f}, {0.85f, 0.85f, 0.9f}, {0.25f, 0.4f, 0.7f}, {0.6f, 0.25f, 0.2f}};
    const int n = across(8, 2.2f);
    const ImVec2 cell = rowCell(n, em * 2.4f);
    for (std::size_t i = 0; i < std::size(kSwatches); ++i) {
        if (i % static_cast<std::size_t>(n)) ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        const auto& c = kSwatches[i];
        if (ImGui::ColorButton("##sw", {c[0], c[1], c[2], 1.0f}, ImGuiColorEditFlags_NoTooltip, cell)) b.colour = c;
        ImGui::PopID();
    }
    ImGui::SetNextItemWidth(-1);
    ImGui::ColorPicker3("##colour", b.colour.data(), ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoSidePreview);
    if (bigButton("Fill the whole level with this colour", false, rowCell(1, em * 2.2f)))
        everyTile(scene, [](tl::Tile& t, const Brush& br) {
            for (std::size_t k = 0; k < 3; ++k) t.color[k] = static_cast<std::uint8_t>(br.colour[k] * 255.0f + 0.5f);
        });
}

void heightControls() {
    Brush& b = state().brush;
    const float em = ImGui::GetFontSize();
    const ImVec2 half = rowCell(2, em * 3.0f);
    if (bigButton("Raise", b.raise, half)) b.raise = true;
    ImGui::SameLine();
    if (bigButton("Lower", !b.raise, half)) b.raise = false;
    ImGui::SeparatorText("Levels a dab");
    const ImVec2 third = rowCell(3, em * 2.4f);
    for (int d = 1; d <= 3; ++d) {
        if (d > 1) ImGui::SameLine();
        if (bigButton(std::format("{}##delta", d).c_str(), b.delta == d, third)) b.delta = d;
    }
    ImGui::SeparatorText("Radius (tiles)");
    const ImVec2 fifth = rowCell(5, em * 2.4f);
    for (int r = 1; r <= 10; ++r) {
        if ((r - 1) % 5) ImGui::SameLine();
        if (bigButton(std::format("{}##radius", r).c_str(), b.radius == r, fifth)) b.radius = r;
    }
}

} // namespace

void brushPanel(Editor& ed) {
    Scene& scene = ed.scene();
    State& g = state();
    const tl::TileMap* map = tl::currentTileMap();
    if (!map) return ImGui::TextDisabled("Tile editor: not a tile level.");
    const float em = ImGui::GetFontSize();
    Brush& b = g.brush;

    // On / off: the biggest button there is.
    ImGui::PushStyleColor(ImGuiCol_Button, g.on ? IM_COL32(40, 150, 80, 255) : IM_COL32(70, 70, 76, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, g.on ? IM_COL32(50, 175, 95, 255) : IM_COL32(90, 90, 98, 255));
    if (ImGui::Button(g.on ? "PAINTING: click the level to paint (Shift: click through; Esc: off)" : "Paint tiles (off)", rowCell(1, em * 2.8f)))
        ed.toggleMode(kPaintMode); // the editor's state machine: g.on follows (enter / exit)
    ImGui::PopStyleColor(2);

    static const char* kModes[] = {"Shape", "Texture", "Colour", "Height"};
    const int modesAcross = across(4, 5.0f);
    const ImVec2 mode = rowCell(modesAcross, em * 2.6f);
    for (int m = 0; m < 4; ++m) {
        if (m % modesAcross) ImGui::SameLine();
        if (bigButton(kModes[m], static_cast<int>(b.mode) == m, mode)) b.mode = static_cast<Mode>(m);
    }

    // What a dab leaves: big, from above at an angle.
    ImGui::SeparatorText("Preview");
    const tl::TileMaterials* mats = tl::currentTileMaterials();
    const TextureHandle atlas = tl::currentTileAtlas();
    const ImTextureID atlasId = static_cast<ImTextureID>(atlas && scene.renderer ? scene.renderer->imguiTexture(atlas) : 0);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 box(ImGui::GetContentRegionAvail().x, em * 11.0f);
    ImGui::Dummy(box);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, {a.x + box.x, a.y + box.y}, IM_COL32(30, 32, 38, 255), 4.0f);
    drawIso(dl, {a.x + 8, a.y + 8}, {a.x + box.x - 8, a.y + box.y - 8}, previewTiles(), mats, atlasId);
    ImGui::Checkbox("Ghost under the cursor", &g.ghost);

    switch (b.mode) {
    case Mode::Tileset: tilesetControls(); break;
    case Mode::Texture: textureControls(scene); break;
    case Mode::Colour: colourControls(scene); break;
    case Mode::Height: heightControls(); break;
    }

    ImGui::Separator();
    const ImVec2 third = rowCell(3, em * 2.4f);
    ImGui::BeginDisabled(g.undo.empty());
    if (ImGui::Button(std::format("Undo ({})", g.undo.size()).c_str(), third)) undoStroke(scene);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Save tiles", third)) {
        if (const std::string why = save(); !why.empty()) log::warn("tile editor: {}", why);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset flat", third)) everyTile(scene, [](tl::Tile& t, const Brush&) { t.level = 0, t.preset = 0, t.rotation = 0; });
    ImGui::SetItemTooltip("Every tile to flat at level 0 (keeps textures and colours)");
    ImGui::TextDisabled("%s", tl::currentTileSidecar().empty() ? "no sidecar: cannot save" : tl::currentTileSidecar().c_str());
}

void drawGhost(const tl::TileMap& map, glm::ivec2 centre) {
    State& g = state();
    const std::vector<glm::ivec2> tiles = brushTiles(centre);
    const Pattern pattern = currentPattern();
    const glm::vec3 up(0.0f, 0.04f, 0.0f);
    const draw::Style outline{glm::vec4(0.3f, 1.0f, 0.5f, 0.6f)};
    glm::vec4 ghostColour(0.35f, 0.9f, 1.0f, 1.0f);
    if (g.brush.mode == Mode::Colour) ghostColour = glm::vec4(g.brush.colour[0], g.brush.colour[1], g.brush.colour[2], 1.0f);
    const draw::Style ghost{ghostColour};
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        const glm::ivec2 t = tiles[i];
        if (!map.contains(t.x, t.y)) continue;
        const auto now = tl::tileTopCorners(map, t.x, t.y);
        std::array<glm::vec3, 4> pts;
        for (std::size_t k = 0; k < 4; ++k) pts[k] = now[k] + up;
        draw::polyline(pts, outline, true); // where the brush is
        if (!g.ghost) continue;
        ++g.ghostTiles;
        const tl::Tile after = brushResult(map.at(t.x, t.y), i, pattern);
        const tl::TileCorners c = tl::presetCorners(after.preset, after.rotation);
        IsoTile it{t.x, t.y, after};
        std::array<glm::vec3, 4> gp;
        for (int k = 0; k < 4; ++k) gp[static_cast<std::size_t>(k)] = cornerPoint(it, k, c) + up * 2.0f;
        const glm::vec3 mid(t.x + 0.5f, after.level * tl::kStepHeight + c.middle * tl::kStepHeight * 0.5f + 0.08f, t.y + 0.5f);
        draw::polyline(gp, ghost, true); // what it leaves: its top, its creases
        for (const glm::vec3& p : gp) draw::line(mid, p, ghost);
        if (after.level != map.at(t.x, t.y).level) // a level change: where it goes from
            for (std::size_t k = 0; k < 4; ++k) draw::line(pts[k], gp[k], draw::Style{glm::vec4(ghostColour.r, ghostColour.g, ghostColour.b, 0.5f)});
    }
}

} // namespace squadfare::tile_brush
