#include "render/render_util.h"

#include <dangine/log.h>
#include <dangine/renderer.h>

#include <fstream>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_TGA
#define STBI_ONLY_BMP
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#endif
#include <stb_image.h>
#include <stb_image_write.h> // implemented in devtools/tools.cpp
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace dangine {

TextureHandle loadTexture(Renderer& renderer, const std::string& relativePath) {
    bool ok = false;
    const std::string bytes = readAssetFile(relativePath, &ok);
    if (!ok) {
        log::error("texture not found: {}", relativePath);
        return 0;
    }
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),
                                            static_cast<int>(bytes.size()), &w, &h, &channels, 4);
    if (!pixels) {
        log::error("texture decode failed: {} ({})", relativePath, stbi_failure_reason());
        return 0;
    }
    TextureHandle handle = renderer.createTexture(w, h, pixels);
    stbi_image_free(pixels);
    log::info("texture {} ({}x{}) -> #{}", relativePath, w, h, handle);
    return handle;
}

bool savePng(const std::string& path, int width, int height, const std::uint8_t* rgba) {
    std::vector<std::uint8_t> png;
    const auto append = [](void* ctx, void* data, int size) {
        auto* out = static_cast<std::vector<std::uint8_t>*>(ctx);
        out->insert(out->end(), static_cast<std::uint8_t*>(data), static_cast<std::uint8_t*>(data) + size);
    };
    if (!stbi_write_png_to_func(append, &png, width, height, 4, rgba, width * 4)) return false;
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return static_cast<bool>(file);
}

} // namespace dangine
