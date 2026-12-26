// draw.h's default backend: world lines on the renderer's full-res overlay (one line mesh per colour,
// freed the frame after), screen shapes on its 2D canvas.
#include <dangine/draw.h>

#include <dangine/renderer.h>

#include <algorithm>
#include <tuple>

namespace dangine::draw {
namespace {

class RendererBackend final : public Backend {
public:
    void lines(Renderer& r, std::span<const Line> in) override {
        if (owner_ == &r)
            for (const MeshHandle m : meshes_) r.destroyMesh(m); // drawn last frame, done with now
        meshes_.clear();
        owner_ = &r;
        // One line mesh per colour (the overlay's wire lines are one flat colour each).
        std::vector<Line> sorted(in.begin(), in.end());
        std::stable_sort(sorted.begin(), sorted.end(), [](const Line& a, const Line& b) {
            return std::tie(a.colour.r, a.colour.g, a.colour.b, a.colour.a) < std::tie(b.colour.r, b.colour.g, b.colour.b, b.colour.a);
        });
        for (std::size_t i = 0; i < sorted.size();) {
            MeshData md;
            md.lines = true;
            const glm::vec4 colour = sorted[i].colour;
            for (; i < sorted.size() && sorted[i].colour == colour; ++i) {
                const auto first = static_cast<std::uint32_t>(md.vertices.size());
                Vertex v{};
                v.position = sorted[i].a;
                md.vertices.push_back(v);
                v.position = sorted[i].b;
                md.vertices.push_back(v);
                md.indices.push_back(first);
                md.indices.push_back(first + 1);
            }
            if (const MeshHandle m = r.createMesh(md)) {
                r.drawOverlayWire(m, glm::mat4(1.0f), colour, m);
                meshes_.push_back(m);
            }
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
