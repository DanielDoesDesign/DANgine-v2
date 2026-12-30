#pragma once
// Prefab thumbnails for the editor's Place palette: each prefab's look as the place ghost draws it
// (prefab_look.h prefabMeshes: nothing spawned), rendered offscreen from a 3/4 view fitted to its
// bounds (a sub-viewport: Renderer::beginSubViewport).
// Built lazily, a few milliseconds per frame, so the editor never hitches.
#include <dangine/renderer.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

struct Scene;
struct PrefabRegistry;

// The thumbnail cache. Create one in the editor; call update every frame until ready().
class Thumbnails {
public:
    explicit Thumbnails(int size = 64);
    ~Thumbnails();

    // Builds missing thumbnails: at least one, then more while under `budgetMs` this call. Call
    // during onRender (any point: the frame's 3D state is restored). True once all are built.
    bool update(Scene& scene, Renderer& r, float budgetMs = 3.0f);
    // ImGui texture id of the prefab's thumbnail (rows bottom-up: uv0 (0, 1), uv1 (1, 0)); 0 while
    // not ready or for an unknown prefab.
    std::uintptr_t texture(std::string_view prefab) const;
    // The prefab's thumbnail, built now if it is missing (the game's loot icons); 0 for an unknown prefab.
    TextureHandle ensure(Scene& scene, Renderer& r, std::string_view prefab);
    // Drops every thumbnail so they build again (after assets change).
    void reset(Renderer& r);
    // The renderer texture (not the ImGui id), 0 if not built.
    TextureHandle handle(std::string_view prefab) const;
    // Side length in pixels.
    int size() const { return size_; }
    // True when every prefab has one.
    bool ready() const { return loaded_ && built_ == prefabNames_.size(); }
    // The prefabs, in the game's order (scene.prefabs.list(), read on the first update or ensure).
    const std::vector<std::string_view>& names() const { return prefabNames_; }
    // Writes every thumbnail into one PNG grid in names() order (row-major). Needs them ready.
    bool saveContactSheet(Renderer& r, const std::string& path, int columns = 8) const;
    // The thumbs_test command: at the next finishFrame, rebuild every thumbnail (timed) and write a
    // contact sheet to `path`.
    void requestContactSheet(std::string path) { pendingSheet_ = std::move(path); }
    // Call at the end of onRender (after the scene, so the frame's state survives it).
    void finishFrame(Scene& scene, Renderer& r);

private:
    void build(Scene& scene, Renderer& r, std::size_t index);
    void load(const Scene& scene); // the prefab names, once

    int size_;
    std::vector<std::string_view> prefabNames_;
    std::vector<TextureHandle> textures_; // per prefab, 0 = not built
    std::vector<std::uintptr_t> imguiIds_;
    std::size_t built_ = 0;
    bool loaded_ = false;
    std::string pendingSheet_; // requestContactSheet
};

// An ImGui grid of prefab thumbnails with captions (names containing `filter`, case ignored;
// null or "" shows all). `selected` is an index into thumbs.names(); a click sets it and returns
// true. Thumbnails still building show as blank buttons.
bool prefabPalette(const Thumbnails& thumbs, int& selected, const char* filter = nullptr, float cell = 64.0f);
// The same in the prefabs' folders (PrefabRegistry::groupOf, a heading each), only the prefabs `show`
// accepts (null: all): the editor's Place panels.
// `dragged` (optional): the cell being dragged out this frame, else left as it was.
bool prefabPalette(const Thumbnails& thumbs, const PrefabRegistry& prefabs, int& selected, const std::function<bool(std::string_view)>& show,
                   const char* filter = nullptr, float cell = 64.0f, int* dragged = nullptr);

// The thumbs_test console command on `thumbs` (requestContactSheet).
void registerThumbnailCommands(Thumbnails& thumbs);

} // namespace dangine
