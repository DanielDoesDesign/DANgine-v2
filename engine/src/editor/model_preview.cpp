// A model shown offscreen and orbited (model_preview.h).
#include <dangine/editor/model_preview.h>
#include <dangine/editor/asset_index.h>

#include <dangine/camera.h>
#include <dangine/editor/frames.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <vector>

namespace fs = std::filesystem;

namespace dangine {

namespace {

bool hasTexture(const ModelAsset& m) {
    for (TextureHandle t : m.textures)
        if (t) return true;
    return false;
}

} // namespace

void ModelPreview::show(const std::string& path) {
    if (path == path_) return;
    path_ = path;
    distance = 0.0f, drawn = -1.0;
    info.clear(), json = nullptr;
}

bool ModelPreview::seen() const { return seenFrame_ >= ImGui::GetFrameCount() - 1; }

// `m` holding the model at `path` (read from disk by loadModelAsset); the one it held before freed. Null
// when it does not load (tried once until another path is asked for).
const ModelAsset* ModelPreview::load(Renderer& r, Own& m, const std::string& path) {
    if (m.path != path) {
        for (MeshHandle h : m.asset.meshes) r.destroyMesh(h);
        for (MeshHandle h : m.asset.litMeshes) r.destroyMesh(h);
        for (TextureHandle t : m.asset.textures)
            if (t) r.destroyTexture(t);
        m.asset = {}, m.path = path;
        if (!path.empty() && !loadModelAsset(r, path, m.asset)) m.asset = {};
    }
    return m.asset.meshes.empty() ? nullptr : &m.asset;
}

void ModelPreview::view(Renderer* r, bool toolbar) {
    seenFrame_ = ImGui::GetFrameCount();
    if (toolbar) {
        ImGui::Checkbox("Wireframe", &wire);
        ImGui::SameLine();
        ImGui::Checkbox("Turntable", &spin);
        ImGui::SameLine();
        if (ImGui::Button("Reset view")) resetView();
        ImGui::SameLine();
        ImGui::TextDisabled("drag: orbit, wheel: zoom");
    }
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    viewSize = {std::max(64.0f, avail.x), std::max(64.0f, avail.y)};
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##model", avail.x > 1 && avail.y > 1 ? avail : ImVec2(64, 64));
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
        yaw -= ImGui::GetIO().MouseDelta.x * 0.01f;
        pitch = std::clamp(pitch - ImGui::GetIO().MouseDelta.y * 0.01f, -1.5f, 1.5f);
    }
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) distance *= std::pow(0.88f, ImGui::GetIO().MouseWheel);
    if (spin) yaw += ImGui::GetIO().DeltaTime * 0.6f, editor::keepFramesComing();
    if (r && target_ && renders > 0 && model_.path == path_ && !model_.asset.meshes.empty())
        ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(r->imguiTexture(target_)), at,
                                             {at.x + static_cast<float>(targetSize_.x), at.y + static_cast<float>(targetSize_.y)}, {0, 1}, {1, 0});
    else if (!path_.empty() && model_.path == path_)
        ImGui::GetWindowDrawList()->AddText({at.x + 8, at.y + 8}, IM_COL32(160, 160, 160, 255), std::format("Cannot load {}", path_).c_str());
}

void ModelPreview::render(Renderer& r) {
    if (path_.empty()) { // nothing shown: free it all
        load(r, model_, ""), load(r, namesake_, "");
        if (target_) r.destroyTexture(target_), target_ = 0, targetSize_ = {0, 0};
        return;
    }
    const ModelAsset* model = load(r, model_, path_);
    if (!model) return void(info = "does not load\n");
    // No texture on any part (a stray export whose .mtl is gone): the textured model of the same name,
    // when there is one (a Blockbench model in its own folder: guns/laser_rifle/laser_rifle.obj).
    std::string shownAs;
    if (!hasTexture(*model)) {
        const std::string stem = fs::path(path_).stem().string();
        for (const AssetEntry& other : assetEntries()) {
            if (other.kind != AssetKind::Model || other.name == path_ || fs::path(other.name).stem().string() != stem) continue;
            if (const ModelAsset* m = load(r, namesake_, other.name); m && hasTexture(*m)) {
                model = m, shownAs = other.name;
                break;
            }
        }
    }
    const glm::ivec2 size(static_cast<int>(viewSize.x), static_cast<int>(viewSize.y));
    if (size != targetSize_ || !target_) {
        if (target_) r.destroyTexture(target_);
        target_ = r.createSubViewport(size.x, size.y), targetSize_ = size;
    }
    const glm::vec3 lo = model->obj.boundsMin, hi = model->obj.boundsMax;
    const glm::vec3 centre = (lo + hi) * 0.5f;
    const float radius = std::max(glm::length(hi - lo) * 0.5f, 0.05f);
    if (distance <= 0.0f) distance = radius * 3.2f;
    Camera cam;
    cam.yaw = yaw, cam.pitch = pitch, cam.fovY = glm::radians(40.0f);
    cam.position = centre - cam.forward() * distance;
    cam.nearPlane = std::max(0.01f, distance - radius * 2.0f), cam.farPlane = distance + radius * 2.0f;
    std::size_t textured = 0;
    for (TextureHandle t : model->textures) textured += t != 0;
    info = std::format("{} parts ({} textured), {} objects, bounds {:.2f} x {:.2f} x {:.2f} m\n", model->meshes.size(), textured, model->obj.objects.size(),
                       hi.x - lo.x, hi.y - lo.y, hi.z - lo.z);
    if (!shownAs.empty()) info += std::format("untextured: showing the textured {}\n", shownAs);
    json = {{"parts", model->meshes.size()}, {"textured", textured}, {"objects", model->obj.objects.size()},
            {"bounds", {std::round((hi.x - lo.x) * 100.0) / 100.0, std::round((hi.y - lo.y) * 100.0) / 100.0, std::round((hi.z - lo.z) * 100.0) / 100.0}}};
    if (!shownAs.empty()) json["shown_as"] = shownAs;
    if (!target_ || !r.beginSubViewport(target_, {0.16f, 0.17f, 0.2f, 1.0f})) return;
    r.setCamera(cam);
    r.setFog({});
    r.setWireframe(wire);
    for (std::size_t i = 0; i < model->meshes.size(); ++i) r.world().drawMesh(model->meshes[i], model->textures[i], glm::mat4(1.0f), glm::vec4(1.0f));
    r.setWireframe(false);
    r.endSubViewport();
    ++renders;
    if (probe) { // a readback (slow): the pixels that are not the background
        probe = false;
        int w = 0, h = 0;
        std::vector<std::uint8_t> rgba;
        if (r.readTexture(target_, w, h, rgba) && w * h > 0) {
            std::size_t n = 0;
            for (std::size_t i = 0; i + 3 < rgba.size(); i += 4)
                n += std::abs(rgba[i] - 41) + std::abs(rgba[i + 1] - 43) + std::abs(rgba[i + 2] - 51) > 12;
            drawn = static_cast<double>(n) / (static_cast<double>(w) * h);
        }
    }
}

} // namespace dangine
