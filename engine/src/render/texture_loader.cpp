#include "render/render_util.h"

#include <dangine/log.h>
#include <dangine/renderer.h>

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

} // namespace dangine
