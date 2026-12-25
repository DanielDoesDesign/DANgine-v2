#include "thumbnails.h"

#include "prefabs.h"
#include "rigs.h"

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <utility>

namespace {

constexpr glm::vec4 kBackground{0.10f, 0.10f, 0.12f, 1.0f};

glm::mat4 placed(const dangine::Transform& t, float lift) {
    return glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), t.position + glm::vec3(0.0f, lift, 0.0f)),
                                  glm::radians(t.yawDeg), {0, 1, 0}),
                      t.scale);
}

void grow(glm::vec3& lo, glm::vec3& hi, const glm::mat4& m, const glm::vec3& bmin, const glm::vec3& bmax) {
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 c((i & 1) ? bmax.x : bmin.x, (i & 2) ? bmax.y : bmin.y, (i & 4) ? bmax.z : bmin.z);
        const glm::vec3 p(m * glm::vec4(c, 1.0f));
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
}

bool containsNoCase(std::string_view text, const char* filter) {
    if (!filter || !*filter) return true;
    const std::string_view f(filter);
    return std::search(text.begin(), text.end(), f.begin(), f.end(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
           }) != text.end();
}

} // namespace

// The prefabs' own world: spawning runs the real recipes (colliders, sub-prefabs and all) without
// touching the level. Shares the game's asset caches so nothing loads twice.
struct Thumbnails::Scratch {
    GameContext ctx;
};

Thumbnails::Thumbnails(int size) : size_(std::clamp(size, 8, 512)), prefabNames_(prefabNames()) {
    textures_.assign(prefabNames_.size(), 0);
    imguiIds_.assign(prefabNames_.size(), 0);
}

Thumbnails::~Thumbnails() = default; // textures go with the renderer

bool Thumbnails::update(GameContext& ctx, dangine::Renderer& r, float budgetMs) {
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < textures_.size(); ++i) {
        if (textures_[i]) continue;
        build(ctx, r, i);
        if (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() >= budgetMs) break;
    }
    return ready();
}

void Thumbnails::build(GameContext& ctx, dangine::Renderer& r, std::size_t index) {
    if (!scratch_) {
        scratch_ = std::make_unique<Scratch>();
        scratch_->ctx.assets = ctx.assets;             // handles only: the fixed models
        scratch_->ctx.scene.assets = ctx.scene.assets; // and the shared caches (copies of handles, rigs shared)
    }
    GameContext& sc = scratch_->ctx;
    sc.scene.renderer = &r;
    // Share caches both ways (map inserts keep pointers valid; ModelAsset is plain handles).
    sc.scene.assets.textures.insert(ctx.scene.assets.textures.begin(), ctx.scene.assets.textures.end());
    sc.scene.assets.models.insert(ctx.scene.assets.models.begin(), ctx.scene.assets.models.end());
    sc.scene.assets.rigs.insert(ctx.scene.assets.rigs.begin(), ctx.scene.assets.rigs.end());
    sc.scene.prefabs.create(prefabNames_[index], glm::vec3(0.0f), 0.0f);
    ctx.scene.assets.textures.insert(sc.scene.assets.textures.begin(), sc.scene.assets.textures.end());
    ctx.scene.assets.models.insert(sc.scene.assets.models.begin(), sc.scene.assets.models.end());
    ctx.scene.assets.rigs.insert(sc.scene.assets.rigs.begin(), sc.scene.assets.rigs.end());

    // Bounds of everything it made.
    glm::vec3 lo(1e30f), hi(-1e30f);
    sc.scene.registry.each<dangine::ModelVisual, dangine::Transform>([&](dangine::Entity, dangine::ModelVisual& m, dangine::Transform& t) {
        if (m.model) grow(lo, hi, placed(t, m.lift), m.model->obj.boundsMin, m.model->obj.boundsMax);
    });
    sc.scene.registry.each<dangine::SpriteVisual, dangine::Transform>([&](dangine::Entity, dangine::SpriteVisual& s, dangine::Transform& t) {
        const float hw = s.size.x * 0.5f;
        grow(lo, hi, placed(t, s.lift), {-hw, 0.0f, -hw}, {hw, s.size.y, hw});
    });
    sc.scene.registry.each<dangine::RigVisual, dangine::Transform>([&](dangine::Entity, dangine::RigVisual& v, dangine::Transform& t) {
        glm::vec3 a, b;
        if (v.rig) rigBounds(*v.rig, a, b), grow(lo, hi, placed(t, 0.0f), a, b);
    });
    if (lo.x > hi.x) lo = glm::vec3(-0.5f), hi = glm::vec3(0.5f); // nothing to see

    // 3/4 view from the front right, orthographic, fitted to the bounds.
    dangine::Camera cam;
    cam.ortho = true;
    cam.yaw = glm::radians(35.0f);
    cam.pitch = glm::radians(-28.0f);
    const glm::vec3 centre = (lo + hi) * 0.5f;
    const float radius = std::max(glm::length(hi - lo) * 0.5f, 0.05f);
    cam.position = centre - cam.forward() * (radius * 2.0f + 1.0f);
    cam.nearPlane = 0.05f;
    cam.farPlane = radius * 4.0f + 2.0f;
    glm::vec2 vlo(1e30f), vhi(-1e30f);
    const glm::mat4 view = cam.view();
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 c((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        const glm::vec2 v(view * glm::vec4(c, 1.0f));
        vlo = glm::min(vlo, v);
        vhi = glm::max(vhi, v);
    }
    const glm::vec2 mid = (vlo + vhi) * 0.5f;
    cam.position += cam.right() * mid.x + cam.up() * mid.y;
    cam.orthoHeight = std::max(vhi.x - vlo.x, vhi.y - vlo.y) * 1.08f;

    dangine::TextureHandle& tex = textures_[index];
    tex = r.createRenderTexture(size_, size_);
    if (tex && r.beginOffscreen(tex, kBackground)) {
        r.setCamera(cam);
        r.setFog({});
        sc.scene.registry.each<dangine::ModelVisual, dangine::Transform>([&](dangine::Entity e, dangine::ModelVisual& m, dangine::Transform& t) {
            if (!m.model) return;
            glm::vec3 tint = m.tint;
            if (const dangine::Tint* t2 = sc.scene.registry.get<dangine::Tint>(e)) tint *= t2->color;
            const glm::mat4 mm = placed(t, m.lift);
            for (std::size_t i = 0; i < m.model->meshes.size(); ++i) {
                r.drawMesh(m.model->meshes[i], m.model->textures[i], mm, glm::vec4(tint, 1.0f));
            }
        });
        sc.scene.registry.each<dangine::RigVisual, dangine::Transform>([&](dangine::Entity, dangine::RigVisual& v, dangine::Transform& t) {
            if (v.rig) drawRig(r, *v.rig, nullptr, placed(t, 0.0f), glm::vec4(v.tint, 1.0f)); // rest pose
        });
        sc.scene.registry.each<dangine::SpriteVisual, dangine::Transform>([&](dangine::Entity e, dangine::SpriteVisual& s, dangine::Transform& t) {
            const dangine::Tint* t2 = sc.scene.registry.get<dangine::Tint>(e);
            r.drawSprite(s.texture, t.position + glm::vec3(0.0f, s.lift, 0.0f), s.size, dangine::spriteFrame(0, s.frames),
                         glm::vec4(t2 ? t2->color : glm::vec3(1.0f), 1.0f));
        });
        r.endOffscreen();
    }
    imguiIds_[index] = r.imguiTexture(tex);
    ++built_;

    const std::vector<dangine::Entity> made = sc.scene.registry.entities();
    for (dangine::Entity e : made) sc.scene.registry.destroy(e);
    scratch_->ctx.scene.world.collision.clear();
    sc.scene.world.spawns.clear();
}

dangine::TextureHandle Thumbnails::ensure(GameContext& ctx, dangine::Renderer& r, std::string_view prefab) {
    const auto it = std::find(prefabNames_.begin(), prefabNames_.end(), prefab);
    if (it == prefabNames_.end()) return 0;
    const auto i = static_cast<std::size_t>(it - prefabNames_.begin());
    if (!textures_[i]) build(ctx, r, i);
    return textures_[i];
}

void Thumbnails::reset(dangine::Renderer& r) {
    for (dangine::TextureHandle& t : textures_) r.destroyTexture(std::exchange(t, 0));
    std::fill(imguiIds_.begin(), imguiIds_.end(), 0);
    built_ = 0;
}

std::uintptr_t Thumbnails::texture(std::string_view prefab) const {
    const auto it = std::find(prefabNames_.begin(), prefabNames_.end(), prefab);
    return it == prefabNames_.end() ? 0 : imguiIds_[static_cast<std::size_t>(it - prefabNames_.begin())];
}

dangine::TextureHandle Thumbnails::handle(std::string_view prefab) const {
    const auto it = std::find(prefabNames_.begin(), prefabNames_.end(), prefab);
    return it == prefabNames_.end() ? 0 : textures_[static_cast<std::size_t>(it - prefabNames_.begin())];
}

bool Thumbnails::saveContactSheet(dangine::Renderer& r, const std::string& path, int columns) const {
    if (!ready() || prefabNames_.empty()) return false;
    columns = std::max(columns, 1);
    const int n = static_cast<int>(prefabNames_.size()), rows = (n + columns - 1) / columns, gap = 2;
    const int cell = size_ + gap, w = columns * cell + gap, h = rows * cell + gap;
    std::vector<std::uint8_t> sheet(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 255);
    std::vector<std::uint8_t> px;
    for (int i = 0; i < n; ++i) {
        int tw = 0, th = 0;
        if (!r.readTexture(textures_[static_cast<std::size_t>(i)], tw, th, px)) return false;
        const int ox = gap + (i % columns) * cell, oy = gap + (i / columns) * cell;
        for (int y = 0; y < std::min(th, size_); ++y) {
            std::copy_n(px.data() + static_cast<std::size_t>(y * tw) * 4, static_cast<std::size_t>(std::min(tw, size_)) * 4,
                        sheet.data() + (static_cast<std::size_t>(oy + y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(ox)) * 4);
        }
    }
    return dangine::savePng(path, w, h, sheet.data());
}

bool prefabPalette(const Thumbnails& thumbs, int& selected, const char* filter, float cell) {
    const std::vector<std::string_view>& names = prefabNames();
    const ImGuiStyle& style = ImGui::GetStyle();
    const float item = cell + style.FramePadding.x * 2.0f;
    const int columns = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + style.ItemSpacing.x) /
                                                     (item + style.ItemSpacing.x)));
    bool clicked = false;
    int shown = 0;
    for (int i = 0; i < static_cast<int>(names.size()); ++i) {
        const std::string_view name = names[static_cast<std::size_t>(i)];
        if (!containsNoCase(name, filter)) continue;
        if (shown++ % columns) ImGui::SameLine();
        ImGui::PushID(i);
        ImGui::BeginGroup();
        const bool isSelected = i == selected;
        if (isSelected) ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[ImGuiCol_ButtonActive]);
        const std::uintptr_t tex = thumbs.texture(name);
        const bool hit = tex ? ImGui::ImageButton("##thumb", static_cast<ImTextureID>(tex), ImVec2(cell, cell), ImVec2(0, 1),
                                                  ImVec2(1, 0))
                             : ImGui::Button("...", ImVec2(item, item));
        if (isSelected) ImGui::PopStyleColor();
        // Caption, clipped to the cell.
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float lineH = ImGui::GetTextLineHeight();
        const std::string label(name);
        const float tw = ImGui::CalcTextSize(label.c_str()).x;
        ImGui::Dummy(ImVec2(item, lineH));
        ImGui::GetWindowDrawList()->PushClipRect(at, ImVec2(at.x + item, at.y + lineH), true);
        ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + std::max(0.0f, (item - tw) * 0.5f), at.y),
                                            ImGui::GetColorU32(isSelected ? ImGuiCol_Text : ImGuiCol_TextDisabled),
                                            label.c_str());
        ImGui::GetWindowDrawList()->PopClipRect();
        ImGui::EndGroup();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", label.c_str());
        ImGui::PopID();
        if (hit) {
            selected = i;
            clicked = true;
        }
    }
    return clicked;
}
