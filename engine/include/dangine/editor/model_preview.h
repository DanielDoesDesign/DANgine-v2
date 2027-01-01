// A model shown offscreen and orbited with the mouse: the Assets tab's 3D view and the resource picker's
// preview share it. `view` draws the picture (ImGui, drag to orbit, wheel to zoom); `render`, called
// during the frame's render, draws the model into its own sub-viewport (Renderer::beginSubViewport).
#pragma once

#include <dangine/assets.h>
#include <dangine/renderer.h>

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>

namespace dangine {

class ModelPreview {
public:
    // The model to show ("" none: `render` frees it); the view fits it again when it changes.
    void show(const std::string& path);
    const std::string& path() const { return path_; }

    // The picture filling the space left (ImGui), with the orbit; a toolbar (wireframe, turntable,
    // reset) above it when `toolbar`.
    void view(Renderer* r, bool toolbar = true);
    // Draws the model into the sub-viewport (during the render); frees it all when nothing is shown.
    void render(Renderer& r);
    // `view` was drawn this frame or the last: a preview nobody looks at need not render.
    bool seen() const;
    void resetView() { yaw = 0.6f, pitch = -0.35f, distance = 0.0f; }

    float yaw = 0.6f, pitch = -0.35f, distance = 0.0f; // distance 0: fit on the next render
    bool wire = false, spin = false;
    glm::vec2 viewSize{512.0f};
    std::uint64_t renders = 0;
    std::string info;   // parts, textures, bounds ("does not load")
    nlohmann::json json; // the same, for --json
    bool probe = false;  // count the model's pixels on the next render
    double drawn = -1.0; // the share of the view's pixels the model covered (the probe)

private:
    struct Own {
        std::string path; // "" none
        ModelAsset asset; // empty meshes: it does not load
    };
    const ModelAsset* load(Renderer& r, Own& m, const std::string& path);

    std::string path_;
    Own model_, namesake_; // the model, and its textured namesake when it has no texture
    TextureHandle target_ = 0;
    glm::ivec2 targetSize_{0};
    int seenFrame_ = -10;
};

} // namespace dangine
