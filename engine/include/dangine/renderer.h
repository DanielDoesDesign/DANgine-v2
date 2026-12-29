#pragma once
// Game-facing renderer interface. Backend-neutral: no GL types here.
// Everything is drawn into a low-resolution target that the engine scales up
// with nearest-neighbour filtering for the chunky retro look (or as setBlit says).
#include <dangine/camera.h>

#include <glm/glm.hpp>
#include <cstdint>
#include <string>
#include <span>
#include <string_view>
#include <vector>

namespace dangine {

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
    glm::vec4 color{1.0f}; // multiplied with the texture; use for baked lighting
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices; // triangle list (or, with `lines`, pairs: a line list)
    bool lines = false;                 // a line list (featureEdges): for drawOverlayWire's `edges` only
    // The renderer lights it with the world light (setWorldLight: ambient plus the sun on its normals),
    // over its vertex colours; false: its vertex colours are its light (baked by the level kind).
    bool lit = false;
};

// A light the renderer shades lit meshes with (setSceneLights): a point light, or a spot light (a cone
// along `direction`, full inside cosInner, gone outside cosOuter). Falls off to nothing at `radius`.
struct SceneLight {
    glm::vec3 position{0.0f};
    float radius = 8.0f;
    glm::vec3 color{1.0f}; // times its intensity
    bool spot = false;
    glm::vec3 direction{0.0f, -1.0f, 0.0f}; // spot: unit length
    float cosOuter = 0.82f, cosInner = 0.94f;
};
inline constexpr int kMaxSceneLights = 32;

// The world light (setWorldLight) on meshes made `lit`: colour x (ambient + sunColor x max(0, n . toSun)).
struct WorldLight {
    glm::vec3 ambient{1.0f};
    glm::vec3 sunColor{0.0f};
    glm::vec3 toSun{0.0f, 1.0f, 0.0f}; // unit length, toward the sun
};

// Opaque handles; 0 is "none".
using MeshHandle = std::uint32_t;
using TextureHandle = std::uint32_t;

struct FogSettings {
    glm::vec3 color{0.0f};
    float start = 6.0f; // distance where fog begins
    float end = 30.0f;  // distance of full fog
    // Volumetric haze on top of the distance fog: denser low down (density at heightBase,
    // thinning by e every 1/heightFalloff metres up), and light scattered by it, so lights
    // glow through the air (scatter 0 = off).
    float density = 0.0f;
    float heightBase = 0.0f;
    float heightFalloff = 0.5f;
    float scatter = 0.0f;
    // Orthographic views get no fog unless this is set (an iso game's camera, not the editor's top,
    // front and side views): then start and end are metres from the camera along its view axis.
    bool inOrtho = false;
};

// A light the haze scatters (see FogSettings::scatter); up to kMaxScatterLights per frame.
struct ScatterLight {
    glm::vec3 position{0.0f};
    float radius = 6.0f;
    glm::vec3 color{1.0f};
};
inline constexpr int kMaxScatterLights = 16;

// One piece of text drawn by drawText (kept per frame for devtools: MCP `ui_text`).
struct UITextItem {
    float x = 0.0f, y = 0.0f;
    std::string text;
    bool screen = false; // drawn on the screen layer (UILayer::Screen), in its canvas's pixels
};

// How endFrame filters the frame as it scales it up to the window.
enum class BlitFilter {
    Nearest,     // hard square pixels (the default)
    SmoothPixel, // hard pixels whose edges blend over one screen pixel (t3ssel8r): no uneven pixel
                 // widths at fractional scales, and sub-pixel shifts move the picture smoothly
};

// How endFrame shows the low-res frame (setBlit). The default shows the whole frame, nearest.
// A vertex of Renderer::drawTriangles: UI pixels, straight colour, texture coordinates.
struct Vertex2D {
    glm::vec2 pos{0.0f};
    glm::vec4 colour{1.0f};
    glm::vec2 uv{0.0f};
};

struct BlitSettings {
    // The part of the frame shown: x, y (from the top, like the UI), w, h in frame pixels. Fractions
    // shift the picture by part of a pixel. w or h <= 0: the whole frame.
    glm::vec4 source{0.0f};
    BlitFilter filter = BlitFilter::Nearest;
};

// Where drawRect, drawText and drawImage go (setUILayer).
enum class UILayer {
    Frame,  // the low-res frame's 2D canvas (uiSize), scaled up with the picture
    Screen, // drawn after the upscale over the shown picture, on a canvas of its own (setScreenCanvas):
            // crisp, and it ignores what the blit does (zoom, sub-pixel shifts)
};

// Procedural sky (see drawSky). Colours are linear 0..1.
struct SkySettings {
    glm::vec3 zenith{0.25f, 0.45f, 0.85f};
    glm::vec3 horizon{0.75f, 0.85f, 0.95f};
    glm::vec3 ground{0.35f, 0.4f, 0.35f};
    glm::vec3 sunDirection{0.4f, 0.6f, -0.7f}; // toward the sun
    glm::vec3 sunColor{1.0f, 0.95f, 0.75f};
    float sunSize = 0.9985f;   // cosine of the disc radius
    float cloudCover = 0.45f;  // 0 = clear
    glm::vec3 cloudColor{1.0f}; // lit side of the clouds (mixed with the horizon)
    float cloudHeight = 80.0f;
    float time = 0.0f;         // drifts the clouds
    int bands = 10;            // gradient steps
    // A backdrop instead: a screen gradient from zenith (top) through horizon (middle) to ground
    // (bottom), no sun or clouds. What an orthographic view can show (its rays are all parallel: the
    // procedural sky would be one colour, so it is not drawn there without this).
    bool backdrop = false;
};

struct RenderStats {
    std::uint32_t drawCalls = 0;
    std::uint32_t triangles = 0;
    std::uint32_t flashedSprites = 0; // sprites drawn with SpriteStyle::flash > 0
    // The actor layer (SpriteStyle::actorLayer): sprites drawn on it; the window pixels the tracked
    // ones (SpriteStyle::tracked) covered, counted by the GPU a frame or two late (behind the world:
    // fewer); where the first tracked sprite's point and the world's origin landed, picture pixels
    // from its bottom-left (fractional).
    std::uint32_t actorSprites = 0;
    std::uint32_t trackedPixels = 0;
    glm::vec2 trackedAt{0.0f}, worldOriginAt{0.0f};
    glm::ivec2 actorLayerSize{0}; // its target, window pixels
    // Probe (debugging the depth test): the tracked sprite's point, its depth as the layer computes it
    // and the world frame's depth at that texel (0..1), and the texel.
    float trackedDepth = 0.0f, sceneDepthAtTracked = 0.0f;
    glm::ivec2 trackedTexel{0};
};

// How a sprite's quad turns (drawSprite).
enum class SpriteFacing : std::uint8_t {
    Upright, // stands on its bottom edge, turned about the vertical to face the camera (Doom)
    Camera,  // faces the camera fully, tilting back with its pitch, still standing on its bottom edge
    Ground,  // lies flat on the ground (across SpriteStyle::up), centred on the position: blob shadows
};

// The per-sprite options of drawSprite beyond texture, place, size, frame and tint.
struct SpriteStyle {
    SpriteFacing facing = SpriteFacing::Upright;
    // Metres toward the camera in depth only: where the sprite shows on screen does not change, but it
    // wins the depth test against what stands that close behind it (a camera-facing sprite leaning
    // into the ground or a wall it stands at; a second layer over the first).
    float depthOffset = 0.0f;
    // Metres from `position` to the quad's bottom edge along the quad's own up (Upright: straight up;
    // Camera: tilted with it; negative: below), so a sprite stands on a point inside its cell (the
    // feet) and turns about it. Ground: unused.
    float lift = 0.0f;
    float flash = 0.0f;           // 0..1: the colour blends to white (the hit flash), fog still applies
    glm::vec3 up{0.0f, 1.0f, 0.0f}; // Ground only: the surface normal it lies across
    // Drawn on the actor layer (RenderLayer::Actors), not into the frame: its own pass at the window's
    // resolution after the upscale, at the point given (renderSystem snaps it to the texels only at
    // rest), its art still at the world's texel size, hidden pixel by pixel where the world frame's
    // depth is nearer, drawn far to near. Without an upscale (no blit) it is drawn with the other sprites.
    bool actorLayer = false;
    bool tracked = false; // the renderer reports where it landed and its pixels (RenderStats): the player
};

// GPU resources alive right now (meshes and textures the renderer created and not yet destroyed),
// with their estimated GPU memory: vertex + index bytes, and texels x 4 (x 4/3 with mipmaps).
struct ResourceStats {
    std::uint32_t meshes = 0, textures = 0;
    std::uint64_t meshBytes = 0, textureBytes = 0;
};

// The passes a frame is drawn in, as the scene tree shows them (docs/engine/scene_tree.md): each can
// be hidden for the editor's view (the backend skips its draw calls). Debug lines and labels are
// r_debug_draw's.
enum class RenderLayer : unsigned {
    Sky,      // drawSky
    World,    // drawMesh, drawMeshDithered: level geometry, tiles, models, primitives
    Sprites,  // drawSprite: billboards
    Frame2D,  // the 2D calls on UILayer::Frame: the low-res canvas (menus drawn there)
    Screen2D, // the 2D calls on UILayer::Screen: the HUD over the upscaled picture
    Overlay,  // drawOverlayMesh / drawOverlayWire: gizmos, wireframes
    Actors,   // drawSprite with SpriteStyle::actorLayer: the moving agents, their own pass at window resolution
    Count
};

class Renderer {
public:
    virtual ~Renderer() = default;

    // A pass hidden or shown (all shown at start).
    void setLayerShown(RenderLayer layer, bool shown) {
        const unsigned bit = 1u << static_cast<unsigned>(layer);
        layersHidden_ = shown ? layersHidden_ & ~bit : layersHidden_ | bit;
    }
    bool layerShown(RenderLayer layer) const { return (layersHidden_ & (1u << static_cast<unsigned>(layer))) == 0u; }

    virtual void clear(const glm::vec4& color) = 0;
    // Animated diagnostic pattern (palette bands, checker, moving disc, 1px border).
    virtual void drawTestPattern(float timeSeconds) = 0;
    // Fills the background with the sky as seen from the current camera. Call after
    // setCamera and before any geometry (it does not write depth). Perspective cameras only:
    // it draws nothing for an orthographic one (use clearViewport).
    virtual void drawSky(const SkySettings& sky) = 0;

    // Resources. Safe to call during onInit or any frame.
    virtual MeshHandle createMesh(const MeshData& mesh) = 0;
    virtual void destroyMesh(MeshHandle mesh) = 0;
    // RGBA8, top row first. Nearest filtering, repeat wrapping.
    virtual TextureHandle createTexture(int width, int height, const std::uint8_t* rgba) = 0;
    virtual void destroyTexture(TextureHandle texture) = 0;
    // A texture whose pixels change often (UI canvases drawn on the CPU): one level, clamped,
    // nearest (shown 1:1). updateTexture replaces all of it: same size, top row first, RGBA8 or
    // (bgra) BGRA8 as Blend2D and most CPU rasterisers store it.
    virtual TextureHandle createDynamicTexture(int /*width*/, int /*height*/) { return 0; }
    virtual void updateTexture(TextureHandle /*texture*/, int /*width*/, int /*height*/, const std::uint8_t* /*pixels*/, bool /*bgra*/ = false) {}

    // 3D drawing (into the low-res target, depth tested).
    virtual void setCamera(const Camera& camera) = 0;
    // The current camera's projection x view, with the current viewport's aspect (as the world is drawn).
    virtual glm::mat4 viewProjection() const { return glm::mat4(1.0f); }
    virtual void setFog(const FogSettings& fog) = 0;
    // The light on meshes made with MeshData::lit (the level's environment, environment.h).
    virtual void setWorldLight(const WorldLight& /*light*/) {}
    // The point and spot lights on lit meshes this frame (the nearest kMaxSceneLights; the rest dropped).
    virtual void setSceneLights(const std::vector<SceneLight>& /*lights*/) {}
    // Light is quantised to this many levels for a banded, old-school look (0 = smooth).
    virtual void setLightLevels(int levels) = 0;
    // Brightness of the 3D scene (world, sprites, sky; not the UI): a gamma curve, 1 = as authored,
    // above 1 lifts the shadows.
    virtual void setBrightness(float /*gamma*/) {}
    // Contrast of the shown picture (the world frame as it is upscaled, and the actor layer; not the UI
    // or the debug overlay): colours pushed away from mid-grey by this factor, 1 = as made.
    virtual void setContrast(float /*factor*/) {}
    // The clock of the renderer's own effects (the haze lights' flame flicker), in seconds. Until
    // it is set they run on the wall clock; a game that passes its own clock stops them when it pauses.
    virtual void setEffectsTime(float /*seconds*/) {}
    // The lights the haze glows around this frame (nearest first; extra ones are ignored).
    virtual void setScatterLights(const std::vector<ScatterLight>& /*lights*/) {}
    // Anisotropic filtering for minified textures (1 = off). Some drivers (the D3D12 mapping
    // layer) blur even magnified texels with it on, so it is off by default.
    virtual void setAnisotropy(float /*samples*/) {}
    // Mipmap level-of-detail bias: negative picks sharper mip levels, so distant textures stay
    // crisp instead of averaging into mush (at the cost of a little shimmer).
    virtual void setLodBias(float /*bias*/) {}
    // Mipmaps for minified textures (off: raw nearest texels at every distance, which shimmer).
    virtual void setMipmaps(bool /*on*/) {}
    // The low-res frame as an ImGui texture id (for showing it in a tool window; rows bottom-up,
    // so draw it with uv0 (0, 1), uv1 (1, 0)). 0 if the backend cannot.
    virtual std::uintptr_t frameTexture() const { return 0; }
    // The part of frameTexture the frame covers (1, 1 unless reserveTarget made the texture bigger):
    // in ImGui, uv0 (0, extent.y), uv1 (extent.x, 0).
    virtual glm::vec2 frameTextureExtent() const { return {1.0f, 1.0f}; }

    // Keeps the low-res target's storage at least w x h, so frames of any size up to it reuse the
    // same texture (a camera that zooms by changing the frame size each frame). The frame then fills
    // the storage's bottom-left corner; everything else (viewports, the UI canvas, capture, the
    // blit) sees only the frame. It never shrinks while reserved; 0 x 0 drops the reservation, and
    // the next frame gets storage of its exact size again.
    virtual void reserveTarget(int /*w*/, int /*h*/) {}
    // The target's storage size, and how many times it has been allocated since start.
    virtual glm::ivec2 targetCapacity() const { return {targetWidth(), targetHeight()}; }
    virtual std::uint32_t targetAllocations() const { return 0; }

    // How this frame is shown (see BlitSettings); beginFrame resets it to the default. blit() is the
    // current setting (between frames: the frame on screen).
    virtual void setBlit(const BlitSettings& /*settings*/) {}
    virtual BlitSettings blit() const { return {}; }

    // Which canvas the 2D calls draw on; beginFrame resets it to UILayer::Frame.
    virtual void setUILayer(UILayer /*layer*/) {}
    // The screen layer's canvas size in its own pixels, mapped onto the shown picture (keep its aspect
    // that of the picture). 0 x 0: the picture's size in window pixels. Kept across frames.
    virtual void setScreenCanvas(glm::vec2 /*size*/) {}
    virtual glm::vec2 screenCanvas() const { return {0.0f, 0.0f}; }

    // Reads back the window as presented (picture, screen layer, ImGui): ask with requestWindowRead,
    // the next endFrame reads it before presenting, then take it (RGBA8, top row first; false until
    // then). Slow: tools and tests only (numbers from pixels without saving an image).
    virtual void requestWindowRead() {}
    virtual bool takeWindowRead(int& /*w*/, int& /*h*/, std::vector<std::uint8_t>& /*rgba*/) { return false; }

    // Any texture (createTexture or createRenderTexture) as an ImGui texture id. 0 if unknown.
    virtual std::uintptr_t imguiTexture(TextureHandle /*texture*/) const { return 0; }

    // Offscreen rendering (thumbnails, previews). A render texture is an ordinary texture
    // (drawImage, imguiTexture, destroyTexture) that 3D draws can go into. Its rows are bottom-up
    // like frameTexture: show it with uv0 (0, 1), uv1 (1, 0) in ImGui, or uvRect (0, 1, 1, 0).
    virtual TextureHandle createRenderTexture(int /*width*/, int /*height*/) { return 0; }
    // Between beginOffscreen and endOffscreen, the 3D calls (setCamera, setFog, setLightLevels,
    // setScatterLights, clearViewport, drawSky, drawMesh, drawSprite) draw into `target`, which
    // is cleared to `clearColor` (depth too) with the viewport covering it and wireframe off.
    // The 2D overlay (drawRect, drawText, drawImage) still goes to the frame. Call during the
    // game's onRender, before or after the scene: the frame's camera, fog, light levels, scatter
    // lights, viewport, wireframe and queued sprites are kept and restored by endOffscreen.
    // No nesting. Returns false (and draws nothing offscreen) if `target` is not a render texture.
    virtual bool beginOffscreen(TextureHandle /*target*/, const glm::vec4& /*clearColor*/) { return false; }
    virtual void endOffscreen() {}
    // Reads a texture back as RGBA8, top row first (render textures are flipped for you). Slow:
    // tools and tests only.
    virtual bool readTexture(TextureHandle /*texture*/, int& /*width*/, int& /*height*/,
                             std::vector<std::uint8_t>& /*rgba*/) { return false; }
    // World meshes and sprites as lines (debug); the 2D overlay and the sky stay solid.
    // Applies to 3D draws after the call, so it can differ per viewport within a frame.
    virtual void setWireframe(bool /*on*/) {}
    // Debug: count the tracked sprites' pixels (GPU queries) and read the world's depth under the
    // tracked point back each frame (RenderStats' tracked fields). Off: the readback stalls the frame.
    virtual void setActorProbe(bool /*on*/) {}

    // Sub-rectangle of the low-res target for the 3D draws that follow (sky, meshes, sprites), in
    // target pixels with the origin top-left (like the UI, but target pixels, not UI pixels);
    // clamped to the target. The projection's aspect comes from it. The 2D overlay always covers
    // the whole target. Reset to the whole target at the start of every frame. Several views per
    // frame: setViewport -> clearViewport -> setCamera -> setWireframe -> draws, per view, then
    // resetViewport. Sprites are flushed whenever the viewport, camera or wireframe changes, so
    // each view's sprites use its own camera.
    virtual void setViewport(int x, int y, int w, int h) = 0;
    virtual void resetViewport() = 0;
    // Clears colour and depth inside the current viewport only (clear() clears the whole target).
    virtual void clearViewport(const glm::vec4& color) = 0;
    // `tint` multiplies the mesh's vertex colours: use it to light moving objects
    // (e.g. with sampleGridLight at their position).
    virtual void drawMesh(MeshHandle mesh, TextureHandle texture, const glm::mat4& model,
                          const glm::vec4& tint = glm::vec4(1.0f)) = 0;
    // drawMesh with only `coverage` (0..1) of its pixels drawn, in a fixed 4x4 ordered-dither
    // pattern on the screen: see-through without blending or sorting (placement ghosts, fading
    // props). 1 is drawMesh.
    virtual void drawMeshDithered(MeshHandle mesh, TextureHandle texture, const glm::mat4& model,
                                  const glm::vec4& tint, float coverage) {
        if (coverage > 0.0f) drawMesh(mesh, texture, model, tint);
    }
    // drawMeshDithered lit by the world light and the scene lights whatever the mesh's own `lit`
    // (moving models on a level lit by its environment: the sun on their faces, as the tiles').
    virtual void drawMeshLit(MeshHandle mesh, TextureHandle texture, const glm::mat4& model,
                             const glm::vec4& tint = glm::vec4(1.0f), float coverage = 1.0f) {
        drawMeshDithered(mesh, texture, model, tint, coverage);
    }

    // Overlay meshes (editor gizmos: arrows, rings, handles, translucent boxes): drawn after the
    // frame at the window's full resolution over the frame's area, so they stay crisp however
    // low-res the frame is. Each uses the camera current when queued (setCamera) with the frame's
    // aspect and the current viewport's place in the frame, so it lines up with the world. Depth
    // tested only among themselves (always on top of the world); colour x vertex colour x (ambient
    // + a light fixed to the viewer); alpha-blended: opaque ones (color.a >= 1) first, then
    // translucent ones far to near without writing depth. Queue during onRender; cleared each
    // frame. Ignored between beginOffscreen and endOffscreen. Not counted in lastFrameStats.
    virtual void drawOverlayMesh(MeshHandle /*mesh*/, const glm::mat4& /*model*/, const glm::vec4& /*color*/) {}
    // A mesh's triangle edges as thin full-resolution lines in a flat colour (editor wireframe over
    // the level), drawn before the overlay meshes. Edges hidden behind other queued wire meshes
    // stay hidden (they are depth tested against all of them); overlay meshes draw on top.
    // `edges` (a line mesh, MeshData::lines): drawn instead of the triangle edges. color.a == 0:
    // no lines, the surface only hides what is behind it.
    virtual void drawOverlayWire(MeshHandle /*mesh*/, const glm::mat4& /*model*/, const glm::vec4& /*color*/,
                                 MeshHandle /*edges*/ = 0) {}
    // When the app shows the frame itself (App::showsFrame: an ImGui window), the frame as the window
    // would show it: the blit (setBlit: the shown part, nearest or smooth pixel, a pixel camera's
    // sub-texel shift), the screen layer and the overlay, at the scene area's size in window pixels.
    // Rows bottom-up (ImGui uv0 (0, 1), uv1 (1, 0)). The id stays the same across resizes.
    virtual std::uintptr_t shownTexture() const { return 0; }

    // Billboard sprite: by default (Doom-style) an upright quad standing on `position` (bottom
    // centre), turned about the vertical axis to face the camera; `style` picks another facing, a
    // depth offset and a white flash (SpriteStyle). Uses the texture's alpha as a cut-out and gets
    // the same fog and light bands as the world. `uvRect` = (u0, v0, u1, v1) selects a frame of a
    // sprite sheet (see spriteFrame). Drawn at the end of the frame, or of the view (when the
    // viewport, camera or wireframe changes).
    virtual void drawSprite(TextureHandle texture, const glm::vec3& position, glm::vec2 size,
                            const glm::vec4& uvRect = {0.0f, 0.0f, 1.0f, 1.0f},
                            const glm::vec4& tint = glm::vec4(1.0f), const SpriteStyle& style = {}) = 0;

    // 2D overlay in UI pixels, origin top-left: a virtual canvas of uiSize() (about 400 lines,
    // scaled up by a whole number), so text stays chunky whatever the render resolution. On the
    // screen layer (setUILayer) the canvas is screenCanvas() instead. Text is ASCII (stb_easy_font),
    // about 6 px per character and 12 px per line; a newline starts a new line.
    virtual void drawRect(float x, float y, float w, float h, const glm::vec4& color) = 0;
    virtual void drawText(float x, float y, std::string_view text, const glm::vec4& color) = 0;
    // A textured quad in UI pixels (held weapons, item icons): alpha is a cut-out, `tint` multiplies.
    // Layered in call order with rects and text.
    virtual void drawImage(TextureHandle texture, float x, float y, float w, float h,
                           const glm::vec4& uvRect = {0.0f, 0.0f, 1.0f, 1.0f},
                           const glm::vec4& tint = glm::vec4(1.0f)) = 0;
    // drawImage with the texture's alpha blended (straight alpha) instead of cut out: anti-aliased
    // pictures such as a Blend2D canvas (draw.h's Blend2D backend).
    virtual void drawImageBlended(TextureHandle texture, float x, float y, float w, float h,
                                  const glm::vec4& uvRect = {0.0f, 0.0f, 1.0f, 1.0f}, const glm::vec4& tint = glm::vec4(1.0f)) {
        drawImage(texture, x, y, w, h, uvRect, tint);
    }

    // Free-form 2D triangles on the current UI layer, in its pixels (a UI library's geometry): three
    // `indices` into `vertices` per triangle, moved by `offset`. Textured when `texture` is set, its
    // alpha blended; colours straight (not premultiplied). Layered in call order with the rest.
    virtual void drawTriangles(TextureHandle /*texture*/, std::span<const Vertex2D> /*vertices*/, std::span<const int> /*indices*/,
                               glm::vec2 /*offset*/ = {}) {}
    // Clips the 2D draws that follow on the current UI layer to a rectangle in its pixels (x, y, w, h;
    // w or h <= 0: no clip). Each layer starts a frame unclipped.
    virtual void setUIClip(const glm::vec4& /*rect*/) {}

    virtual RenderStats lastFrameStats() const = 0;
    virtual ResourceStats resourceStats() const = 0;
    virtual int targetWidth() const = 0;
    virtual int targetHeight() const = 0;
    virtual glm::vec2 uiSize() const = 0; // 2D overlay canvas size in UI pixels
    // The window pixels the screen layer (setScreenCanvas) was last drawn over; 0 before it was drawn.
    // Its canvas pixel is screenLayerPixels() / screenCanvas() window pixels.
    virtual glm::vec2 screenLayerPixels() const { return glm::vec2(0.0f); }
    virtual std::string apiInfo() const = 0; // e.g. "OpenGL 4.6 ... / Adreno ..."

private:
    unsigned layersHidden_ = 0; // setLayerShown
};

// uvRect of frame `index` in a sheet of `columns` x `rows` equal frames (row-major, top-left first).
inline glm::vec4 spriteFrame(int index, int columns, int rows = 1) {
    const float w = 1.0f / static_cast<float>(columns), h = 1.0f / static_cast<float>(rows);
    const float u = static_cast<float>(index % columns) * w, v = static_cast<float>((index / columns) % rows) * h;
    return {u, v, u + w, v + h};
}

// Size of `text` as drawText would draw it, in UI pixels.
float textWidth(std::string_view text);
float textHeight(std::string_view text);

// Loads a PNG/TGA/BMP (path relative to the executable) via stb_image. 0 on failure.
TextureHandle loadTexture(Renderer& renderer, const std::string& relativePath);
// Writes RGBA8 pixels (top row first) as a PNG file. False on failure.
bool savePng(const std::string& path, int width, int height, const std::uint8_t* rgba);

} // namespace dangine
