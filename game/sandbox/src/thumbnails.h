#pragma once
// Prefab thumbnails for the editor's Place palette: each prefab spawned alone into a scratch
// world and rendered offscreen from a 3/4 view fitted to its bounds (Renderer::beginOffscreen).
// Built lazily, a few milliseconds per frame, so the editor never hitches.
#include "game_context.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The thumbnail cache. Create one in the editor; call update every frame until ready().
class Thumbnails {
public:
    explicit Thumbnails(int size = 64);
    ~Thumbnails();

    // Builds missing thumbnails: at least one, then more while under `budgetMs` this call. Call
    // during onRender (any point: the frame's 3D state is restored). True once all are built.
    bool update(GameContext& ctx, dangine::Renderer& r, float budgetMs = 3.0f);
    // ImGui texture id of the prefab's thumbnail (rows bottom-up: uv0 (0, 1), uv1 (1, 0)); 0 while
    // not ready or for an unknown prefab.
    std::uintptr_t texture(std::string_view prefab) const;
    // The prefab's thumbnail, built now if it is missing (the game's loot icons); 0 for an unknown prefab.
    dangine::TextureHandle ensure(GameContext& ctx, dangine::Renderer& r, std::string_view prefab);
    // Drops every thumbnail so they build again (after assets change).
    void reset(dangine::Renderer& r);
    // The renderer texture (not the ImGui id), 0 if not built.
    dangine::TextureHandle handle(std::string_view prefab) const;
    // Side length in pixels.
    int size() const { return size_; }
    // True when every prefab has one.
    bool ready() const { return built_ == prefabNames_.size(); }
    // Writes every thumbnail into one PNG grid in prefabNames() order (row-major). Needs them ready.
    bool saveContactSheet(dangine::Renderer& r, const std::string& path, int columns = 8) const;

private:
    void build(GameContext& ctx, dangine::Renderer& r, std::size_t index);

    int size_;
    std::vector<std::string_view> prefabNames_;
    std::vector<dangine::TextureHandle> textures_; // per prefab, 0 = not built
    std::vector<std::uintptr_t> imguiIds_;
    std::size_t built_ = 0;
    struct Scratch;
    std::unique_ptr<Scratch> scratch_; // the throwaway world prefabs are spawned into
};

// An ImGui grid of prefab thumbnails with captions (names containing `filter`, case ignored;
// null or "" shows all). `selected` is an index into prefabNames(); a click sets it and returns
// true. Thumbnails still building show as blank buttons.
bool prefabPalette(const Thumbnails& thumbs, int& selected, const char* filter = nullptr, float cell = 64.0f);
