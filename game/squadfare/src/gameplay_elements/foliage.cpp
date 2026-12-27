#include "gameplay_elements/foliage.h"

#include <dangine/components.h>
#include <dangine/image.h>
#include <dangine/log.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr std::string_view kKind = "sprite";
constexpr std::string_view kSourcePrefix = "res://Assets/sprites/foliage/";
constexpr const char* kFolder = "assets/sprites/foliage/";
constexpr float kPixelSize = 0.05f; // every source Sprite3D's pixel_size

struct FoliageTexture {
    TextureHandle handle = 0;
    glm::vec2 pixels{0.0f};
};

// One upload per file, its size kept for the quad.
const FoliageTexture& foliageTexture(Renderer& renderer, const std::string& file) {
    static std::map<std::string, FoliageTexture> cache;
    auto [it, fresh] = cache.try_emplace(file);
    if (fresh) {
        const ImageData img = decodeImage(kFolder + file);
        if (img.valid()) it->second = {uploadImage(renderer, img, file), glm::vec2(img.width, img.height)};
        else log::warn("foliage: no texture {}{}", kFolder, file);
    }
    return it->second;
}

// The editor's dropdown: the source paths of the textures copied over.
std::vector<std::string> foliageChoices() {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& f : std::filesystem::directory_iterator(kFolder, ec))
        if (f.path().extension() == ".png") out.push_back(std::string(kSourcePrefix) + f.path().filename().string());
    return out;
}

const ParamSpec kParams[] = {
    {"texture", ParamKind::Choice, "", "the source's foliage texture (assets/sprites/foliage/)", "foliage"},
};
} // namespace

void registerFoliage(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& p = scene.prefabs;
    registerParamChoices("foliage", foliageChoices);
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>{};
        all.push_back(kKind);
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (kind != kKind) return prev ? prev(kind, at, yawDeg) : kNoEntity;
        Registry& reg = s->registry;
        const EntityId e = reg.create();
        reg.add<Name>(e, {std::string(kind)});
        reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg});
        // Its texture from the entry. Full light, as the agents' sprites are drawn: a static sprite's
        // one light sample reads the grid lighting, which a tile level does not set (near black).
        reg.add<SpriteVisual>(e, {.fullbright = true, .facing = SpriteFacing::Camera});
        return e;
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (kind == kKind) return std::string_view("Foliage");
        return prev ? prev(kind) : std::string_view();
    };
    p.params = [prev = std::move(p.params)](std::string_view kind) -> std::span<const ParamSpec> {
        if (kind == kKind) return kParams;
        return prev ? prev(kind) : std::span<const ParamSpec>();
    };
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        const Name* n = sc.registry.get<Name>(e);
        SpriteVisual* v = sc.registry.get<SpriteVisual>(e);
        if (!n || n->kind != kKind || !v || !sc.renderer) return;
        std::string file = entry.value("texture", std::string());
        if (file.starts_with(kSourcePrefix)) file.erase(0, kSourcePrefix.size());
        const FoliageTexture& t = foliageTexture(*sc.renderer, std::filesystem::path(file).filename().string());
        const float px = entry.value("pixel_size", kPixelSize);
        float offsetY = 0.0f;
        if (const auto o = entry.find("offset"); o != entry.end() && o->is_array() && o->size() == 2) offsetY = (*o)[1].get<float>();
        v->texture = t.handle;
        v->size = t.pixels * px;
        v->lift = offsetY * px - v->size.y * 0.5f; // a Sprite3D is centred on its point, then offset
    };
}

} // namespace squadfare
