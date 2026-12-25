#include "render/render_util.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>
#include <algorithm>

namespace dangine {

Viewport computeLetterbox(int targetW, int targetH, int windowW, int windowH, bool integerScale) {
    if (targetW <= 0 || targetH <= 0 || windowW <= 0 || windowH <= 0) {
        return {0, 0, std::max(windowW, 0), std::max(windowH, 0)};
    }
    double scale = std::min(static_cast<double>(windowW) / targetW, static_cast<double>(windowH) / targetH);
    if (integerScale && scale >= 1.0) {
        scale = static_cast<int>(scale);
    }
    Viewport vp;
    vp.width = std::max(1, static_cast<int>(targetW * scale));
    vp.height = std::max(1, static_cast<int>(targetH * scale));
    vp.x = (windowW - vp.width) / 2;
    vp.y = (windowH - vp.height) / 2;
    return vp;
}

std::string readAssetFile(const std::string& relativePath, bool* ok) {
    const char* base = SDL_GetBasePath();
    std::string path = std::string(base ? base : "") + relativePath;
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    if (ok) {
        *ok = data != nullptr;
    }
    if (!data) {
        return {};
    }
    std::string out(static_cast<const char*>(data), size);
    SDL_free(data);
    return out;
}

} // namespace dangine

#include <glm/gtc/matrix_transform.hpp>

namespace dangine {

glm::mat4 cameraProjection(const Camera& camera, float aspect) {
    if (camera.ortho) {
        const float h = camera.orthoHeight * 0.5f, w = h * aspect;
        return glm::orthoRH_ZO(-w, w, -h, h, camera.nearPlane, camera.farPlane);
    }
    return glm::perspectiveRH_ZO(camera.fovY, aspect, camera.nearPlane, camera.farPlane);
}

} // namespace dangine

#include <dangine/files.h>

namespace dangine {
std::string readTextAsset(const std::string& relativePath, bool* ok) { return readAssetFile(relativePath, ok); }
std::string executableDir() {
    const char* base = SDL_GetBasePath();
    return base ? base : "";
}
namespace {
std::filesystem::path& sourceAssetsPath() {
    static std::filesystem::path dir;
    return dir;
}
} // namespace
void setSourceAssets(const std::filesystem::path& dir) { sourceAssetsPath() = dir; }
const std::filesystem::path& sourceAssets() { return sourceAssetsPath(); }
} // namespace dangine
