// draw.h's default backend: world lines on the renderer's full-res overlay (one line mesh a frame, coloured per vertex,
// freed the frame after), screen shapes on its 2D canvas.
#include <dangine/draw.h>

#include <dangine/renderer.h>

#include <algorithm>

namespace dangine::draw {
namespace {

class RendererBackend final : public Backend {
public:
    void lines(Renderer& r, std::span<const Line> in) override {
        if (owner_ == &r)
            for (const MeshHandle m : meshes_) r.destroyMesh(m); // drawn last frame, done with now
        meshes_.clear();
        owner_ = &r;
        if (in.empty()) return;
        // The whole frame's lines in one line mesh, each vertex carrying its line's colour (the overlay's
        // wire lines are the draw's colour times the vertex's): one mesh and one draw, however many colours.
        MeshData md;
        md.lines = true;
        md.vertices.reserve(in.size() * 2);
        md.indices.reserve(in.size() * 2);
        for (const Line& l : in) {
            const auto first = static_cast<std::uint32_t>(md.vertices.size());
            Vertex v{};
            v.color = l.colour;
            v.position = l.a;
            md.vertices.push_back(v);
            v.position = l.b;
            md.vertices.push_back(v);
            md.indices.push_back(first);
            md.indices.push_back(first + 1);
        }
        if (const MeshHandle m = r.createMesh(md)) {
            r.drawOverlayWire(m, glm::mat4(1.0f), glm::vec4(1.0f), m);
            meshes_.push_back(m);
        }
    }
    void rect(Renderer& r, float x, float y, float w, float h, const glm::vec4& colour) override { r.drawRect(x, y, w, h, colour); }
    void text(Renderer& r, float x, float y, std::string_view t, const glm::vec4& colour) override { r.drawText(x, y, t, colour); }

private:
    std::vector<MeshHandle> meshes_;
    Renderer* owner_ = nullptr;
};

} // namespace

Backend& rendererBackend() {
    static RendererBackend b;
    return b;
}

} // namespace dangine::draw
