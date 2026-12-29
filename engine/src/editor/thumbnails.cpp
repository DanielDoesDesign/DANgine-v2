#include <dangine/editor/thumbnails.h>

#include <dangine/components.h>
#include <dangine/dangine.h>
#include <dangine/primitives.h>
#include <dangine/scene_node.h>
#include <dangine/rigs.h>
#include <dangine/scene.h>

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <utility>

namespace dangine {

namespace {

constexpr glm::vec4 kBackground{0.10f, 0.10f, 0.12f, 1.0f};

glm::mat4 placed(const Transform& t, float lift) {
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

// The prefabs' own scene: spawning runs the real recipes (colliders, sub-prefabs and all) without
// touching the level. Shares the game's asset caches so nothing loads twice.
struct Thumbnails::Scratch {
    std::shared_ptr<Scene> scene;
};

Thumbnails::Thumbnails(int size) : size_(std::clamp(size, 8, 512)) {}

void Thumbnails::load(const Scene& scene) {
    if (loaded_) return;
    loaded_ = true;
    prefabNames_ = scene.prefabs.list();
    textures_.assign(prefabNames_.size(), 0);
    imguiIds_.assign(prefabNames_.size(), 0);
}

Thumbnails::~Thumbnails() = default; // textures go with the renderer

bool Thumbnails::update(Scene& scene, Renderer& r, float budgetMs) {
    load(scene);
    if (!scene.prefabs.scratch) return ready(); // no scratch scene: no pictures
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < textures_.size(); ++i) {
        if (textures_[i]) continue;
        build(scene, r, i);
        if (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() >= budgetMs) break;
    }
    return ready();
}

void Thumbnails::build(Scene& scene, Renderer& r, std::size_t index) {
    if (!scratch_) {
        if (!scene.prefabs.scratch) return;
        scratch_ = std::make_unique<Scratch>();
        scratch_->scene = scene.prefabs.scratch(); // the game copies its asset handles in
        if (!scratch_->scene) return;
    }
    Scene& sc = *scratch_->scene;
    sc.renderer = &r;
    // Share caches both ways (map inserts keep pointers valid; ModelAsset is plain handles).
    sc.assets.textures.insert(scene.assets.textures.begin(), scene.assets.textures.end());
    sc.assets.models.insert(scene.assets.models.begin(), scene.assets.models.end());
    sc.assets.rigs.insert(scene.assets.rigs.begin(), scene.assets.rigs.end());
    sc.prefabs.create(prefabNames_[index], glm::vec3(0.0f), 0.0f);
    scene.assets.textures.insert(sc.assets.textures.begin(), sc.assets.textures.end());
    scene.assets.models.insert(sc.assets.models.begin(), sc.assets.models.end());
    scene.assets.rigs.insert(sc.assets.rigs.begin(), sc.assets.rigs.end());

    // Bounds of everything it made.
    glm::vec3 lo(1e30f), hi(-1e30f);
    sc.registry.each<ModelVisual, Transform>([&](EntityId, ModelVisual& m, Transform& t) {
        if (m.model) grow(lo, hi, placed(t, m.lift), m.model->obj.boundsMin, m.model->obj.boundsMax);
    });
    sc.registry.each<SpriteVisual, Transform>([&](EntityId, SpriteVisual& s, Transform& t) {
        const float hw = s.size.x * 0.5f;
        grow(lo, hi, placed(t, s.lift), {-hw, 0.0f, -hw}, {hw, s.size.y, hw});
    });
    sc.registry.each<RigVisual, Transform>([&](EntityId, RigVisual& v, Transform& t) {
        glm::vec3 a, b;
        if (v.rig) rigBounds(*v.rig, a, b), grow(lo, hi, placed(t, 0.0f), a, b);
    });
    sc.registry.each<Draw3D, Transform>([&](EntityId e, Draw3D& d, Transform&) { // primitives, a building's parts (through their parents)
        if (d.mesh) grow(lo, hi, worldTransform(sc.registry, e), d.boundsMin, d.boundsMax);
    });
    // A light shows nothing: a small ball in its colour where it shines from.
    static const Draw3D lamp = prim::draw3D(r, prim::sphere(0.25f, 0.5f));
    const auto lampAt = [](const Transform& t, const LightSource& l) {
        return glm::translate(glm::mat4(1.0f), t.position + glm::vec3(0.0f, l.height, 0.0f));
    };
    sc.registry.each<LightSource, Transform>([&](EntityId, LightSource& l, Transform& t) { grow(lo, hi, lampAt(t, l), lamp.boundsMin, lamp.boundsMax); });
    if (lo.x > hi.x) lo = glm::vec3(-0.5f), hi = glm::vec3(0.5f); // nothing to see

    // 3/4 view from the front right, orthographic, fitted to the bounds.
    Camera cam;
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

    TextureHandle& tex = textures_[index];
    tex = r.createSubViewport(size_, size_);
    if (tex && r.beginSubViewport(tex, kBackground)) {
        r.setCamera(cam);
        r.setFog({});
        sc.registry.each<ModelVisual, Transform>([&](EntityId e, ModelVisual& m, Transform& t) {
            if (!m.model) return;
            glm::vec3 tint = m.tint;
            if (const Tint* t2 = sc.registry.get<Tint>(e)) tint *= t2->color;
            const glm::mat4 mm = placed(t, m.lift);
            for (std::size_t i = 0; i < m.model->meshes.size(); ++i) {
                r.world().drawMesh(m.model->meshes[i], m.model->textures[i], mm, glm::vec4(tint, 1.0f));
            }
        });
        sc.registry.each<RigVisual, Transform>([&](EntityId, RigVisual& v, Transform& t) {
            if (v.rig) drawRig(r, *v.rig, nullptr, placed(t, 0.0f), glm::vec4(v.tint, 1.0f)); // rest pose
        });
        sc.registry.each<Draw3D, Transform>([&](EntityId e, Draw3D& d, Transform&) {
            if (d.mesh) r.world().drawMesh(d.mesh, 0, worldTransform(sc.registry, e), glm::vec4(d.colour, 1.0f));
        });
        sc.registry.each<LightSource, Transform>([&](EntityId, LightSource& l, Transform& t) {
            r.world().drawMesh(lamp.mesh, 0, lampAt(t, l), glm::vec4(glm::min(l.color, glm::vec3(1.0f)), 1.0f));
        });
        sc.registry.each<SpriteVisual, Transform>([&](EntityId e, SpriteVisual& s, Transform& t) {
            const Tint* t2 = sc.registry.get<Tint>(e);
            r.sprites().drawSprite(s.texture, t.position + glm::vec3(0.0f, s.lift, 0.0f), s.size, spriteFrame(0, s.frames),
                         glm::vec4(t2 ? t2->color : glm::vec3(1.0f), 1.0f));
        });
        r.endSubViewport();
    }
    imguiIds_[index] = r.imguiTexture(tex);
    ++built_;

    const std::vector<EntityId> made = sc.registry.entities();
    for (EntityId e : made) sc.registry.destroy(e);
    sc.world.collision.clear();
    sc.world.spawns.clear();
}

TextureHandle Thumbnails::ensure(Scene& scene, Renderer& r, std::string_view prefab) {
    load(scene);
    const auto it = std::find(prefabNames_.begin(), prefabNames_.end(), prefab);
    if (it == prefabNames_.end()) return 0;
    const auto i = static_cast<std::size_t>(it - prefabNames_.begin());
    if (!textures_[i]) build(scene, r, i);
    return textures_[i];
}

void Thumbnails::reset(Renderer& r) {
    for (TextureHandle& t : textures_) r.destroyTexture(std::exchange(t, 0));
    std::fill(imguiIds_.begin(), imguiIds_.end(), 0);
    built_ = 0;
}

std::uintptr_t Thumbnails::texture(std::string_view prefab) const {
    const auto it = std::find(prefabNames_.begin(), prefabNames_.end(), prefab);
    return it == prefabNames_.end() ? 0 : imguiIds_[static_cast<std::size_t>(it - prefabNames_.begin())];
}

TextureHandle Thumbnails::handle(std::string_view prefab) const {
    const auto it = std::find(prefabNames_.begin(), prefabNames_.end(), prefab);
    return it == prefabNames_.end() ? 0 : textures_[static_cast<std::size_t>(it - prefabNames_.begin())];
}

bool Thumbnails::saveContactSheet(Renderer& r, const std::string& path, int columns) const {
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
    return savePng(path, w, h, sheet.data());
}

namespace {
// One palette cell: the thumbnail (a blank button while it builds) and its caption; true when clicked.
bool paletteCell(const Thumbnails& thumbs, int i, std::string_view name, bool isSelected, float cell) {
    const ImGuiStyle& style = ImGui::GetStyle();
    const float item = cell + style.FramePadding.x * 2.0f;
    ImGui::PushID(i);
    ImGui::BeginGroup();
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
                                        ImGui::GetColorU32(isSelected ? ImGuiCol_Text : ImGuiCol_TextDisabled), label.c_str());
    ImGui::GetWindowDrawList()->PopClipRect();
    ImGui::EndGroup();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", label.c_str());
    ImGui::PopID();
    return hit;
}

int paletteColumns(float cell) {
    const ImGuiStyle& style = ImGui::GetStyle();
    const float item = cell + style.FramePadding.x * 2.0f;
    return std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + style.ItemSpacing.x) / (item + style.ItemSpacing.x)));
}
} // namespace

bool prefabPalette(const Thumbnails& thumbs, int& selected, const char* filter, float cell) {
    const std::vector<std::string_view>& names = thumbs.names();
    const int columns = paletteColumns(cell);
    bool clicked = false;
    int shown = 0;
    for (int i = 0; i < static_cast<int>(names.size()); ++i) {
        const std::string_view name = names[static_cast<std::size_t>(i)];
        if (!containsNoCase(name, filter)) continue;
        if (shown++ % columns) ImGui::SameLine();
        if (paletteCell(thumbs, i, name, i == selected, cell)) selected = i, clicked = true;
    }
    return clicked;
}

bool prefabPalette(const Thumbnails& thumbs, const PrefabRegistry& prefabs, int& selected, const std::function<bool(std::string_view)>& show,
                   const char* filter, float cell) {
    const std::vector<std::string_view>& names = thumbs.names();
    // The folders in the registry's order, then the others as they come.
    std::vector<std::string_view> folders(prefabs.groups.begin(), prefabs.groups.end());
    for (std::string_view n : names)
        if (const std::string_view g = prefabs.groupOf(n); std::ranges::find(folders, g) == folders.end()) folders.push_back(g);
    const int columns = paletteColumns(cell);
    bool clicked = false;
    for (std::string_view folder : folders) {
        int shown = 0;
        for (int i = 0; i < static_cast<int>(names.size()); ++i) {
            const std::string_view name = names[static_cast<std::size_t>(i)];
            if (prefabs.groupOf(name) != folder || (show && !show(name)) || !containsNoCase(name, filter)) continue;
            if (shown == 0) ImGui::SeparatorText(std::string(folder).c_str());
            if (shown++ % columns) ImGui::SameLine();
            if (paletteCell(thumbs, i, name, i == selected, cell)) selected = i, clicked = true;
        }
    }
    return clicked;
}

void Thumbnails::finishFrame(Scene& scene, Renderer& r) {
    if (pendingSheet_.empty()) return;
    const auto t0 = std::chrono::steady_clock::now();
    reset(r); // from scratch every time: the timing covers them all
    update(scene, r, 1e9f);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const bool ok = saveContactSheet(r, pendingSheet_);
    log::info("thumbs_test: {} prefabs in {:.1f} ms; contact sheet {} {}", prefabNames_.size(), ms, pendingSheet_, ok ? "written" : "FAILED");
    pendingSheet_.clear();
}

void registerThumbnailCommands(Thumbnails& thumbs) {
    Thumbnails* t = &thumbs;
    console().addCommand("thumbs_test", "thumbs_test [path=thumbs.png]: build every prefab thumbnail and write a contact sheet",
                         [t](const Console::Args& a, std::string& out) {
                             t->requestContactSheet(a.size() > 1 ? a[1] : "thumbs.png");
                             out += "queued for the next frame (see the log)\n";
                         });
}

} // namespace dangine
