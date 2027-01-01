#include "render/render_util.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <cmath>
#include <filesystem>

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

BlitPlacement placeBlit(int frameW, int frameH, glm::vec4 source, int areaW, int areaH, bool integerScale) {
    if (source.z <= 0.0f || source.w <= 0.0f) source = {0.0f, 0.0f, static_cast<float>(frameW), static_cast<float>(frameH)};
    BlitPlacement out;
    if (integerScale) { // whole multiples of whole texels
        const int sw = std::max(1, static_cast<int>(std::lround(source.z))), sh = std::max(1, static_cast<int>(std::lround(source.w)));
        out.picture = computeLetterbox(sw, sh, areaW, areaH, true);
    } else { // by the source's exact (fractional) shape: a source at the area's aspect fills it, whatever its size
        const double scale = std::min(static_cast<double>(areaW) / source.z, static_cast<double>(areaH) / source.w);
        int w = std::clamp(static_cast<int>(std::lround(source.z * scale)), 1, std::max(areaW, 1));
        int h = std::clamp(static_cast<int>(std::lround(source.w * scale)), 1, std::max(areaH, 1));
        if (areaW - w <= 1) w = areaW; // rounding slop: no one-pixel bar flickering at an edge
        if (areaH - h <= 1) h = areaH;
        out.picture = {(areaW - w) / 2, (areaH - h) / 2, w, h};
    }
    const float sx = static_cast<float>(out.picture.width) / source.z, sy = static_cast<float>(out.picture.height) / source.w;
    const float bottom = static_cast<float>(frameH) - source.y - source.w; // source's bottom edge, GL rows
    out.frame = {static_cast<float>(out.picture.x) - source.x * sx, static_cast<float>(out.picture.y) - bottom * sy,
                 static_cast<float>(frameW) * sx, static_cast<float>(frameH) * sy};
    return out;
}

std::string readAssetFile(const std::string& relativePath, bool* ok) {
    // Relative to the executable's folder; an absolute path (a file from the editor's watched folders,
    // asset_picker.h) is read as it is.
    const char* base = SDL_GetBasePath();
    const bool absolute = std::filesystem::path(relativePath).is_absolute();
    std::string path = absolute ? relativePath : std::string(base ? base : "") + relativePath;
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
