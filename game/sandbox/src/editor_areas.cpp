// The editor's View > Areas in the ortho views and the status bar (the 3D view's lines are the
// game's: area_view.h).
#include "editor.h"

#include <dangine/editor/area_view.h>

#include <format>

void Editor::paintAreas(BLContext& c, const OrthoView& v, const std::function<BLPoint(const glm::vec3&)>& px, double k) {
    const dangine::AreaGraph& graph = dangine::levelAreas(ctx_.scene);
    const std::vector<glm::vec4>& palette = dangine::areaPalette();
    std::vector<BLPath> paths(palette.size() + 1); // per colour, then the portals
    for (const dangine::AreaLine& line : dangine::areaLines(graph, ctx_.scene.world.map)) {
        BLPath& path = paths[line.colour < 0 ? palette.size() : static_cast<std::size_t>(line.colour)];
        path.moveTo(px(line.a));
        path.lineTo(px(line.b));
    }
    const auto rgba = [](const glm::vec4& col) {
        return BLRgba32(static_cast<std::uint32_t>(col.r * 255.0f), static_cast<std::uint32_t>(col.g * 255.0f),
                        static_cast<std::uint32_t>(col.b * 255.0f), static_cast<std::uint32_t>(col.a * 255.0f));
    };
    const glm::vec4 shade = editorTheme() == 1 ? glm::vec4(0.7f, 0.7f, 0.7f, 1.0f) : glm::vec4(1.0f); // darker on the light theme
    c.setStrokeWidth(1.5 * k);
    for (std::size_t i = 0; i < palette.size(); ++i) {
        if (!paths[i].empty()) c.strokePath(paths[i], rgba(palette[i] * shade));
    }
    c.setStrokeWidth(2.0 * k);
    c.strokePath(paths.back(), editorTheme() == 1 ? BLRgba32(40, 40, 40, 255) : BLRgba32(255, 255, 255, 255));
    c.setStrokeWidth(1.0);
    BLFont font;
    if (std::abs(v.v.y) >= 0.5f || graph.tileSize * v.scale < 12.0f || !dangine::uiFont(11.0f * static_cast<float>(k), font)) return;
    const std::vector<int> colour = dangine::areaColours(graph);
    for (const dangine::Area& a : graph.areas) { // Top, zoomed in: each area's id at its centre
        const BLPoint at = px((a.bounds.min + a.bounds.max) * 0.5f);
        const std::string id = std::to_string(a.id);
        c.fillUtf8Text(BLPoint(at.x - 3.0 * k * static_cast<double>(id.size()), at.y + 4.0 * k), font, id.c_str(), id.size(),
                       rgba(palette[static_cast<std::size_t>(colour[static_cast<std::size_t>(a.id)])] * shade));
    }
}

std::string Editor::areaHover(const glm::vec3& point, bool column) const {
    if (!dangine::areasShown(true)) return "";
    const dangine::AreaGraph& graph = dangine::levelAreas(ctx_.scene);
    if (graph.areas.empty()) return "";
    const int id = column ? dangine::areaAtTile(graph, {static_cast<int>(std::floor(point.x / graph.tileSize)),
                                                        static_cast<int>(std::floor(point.z / graph.tileSize))})
                          : dangine::areaAt(graph, point);
    return id >= 0 ? std::format("  area {}", id) : "  no area";
}
