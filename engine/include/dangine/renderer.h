#pragma once
// Game-facing renderer interface. Backend-neutral: no GL types here.
// Everything is drawn into a low-resolution target that the engine scales up
// with nearest-neighbour filtering for the chunky retro look (or as setMainSubViewport says). The
// frame is the main sub-viewport, the viewport shows it: docs/design/RENDER_PIPELINE.md.
#include <dangine/camera.h>

#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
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
    bool lines = false;                 // a line list (featureEdges): a wire's `edges` (EditorOverlay::wire, drawDebugWire), or
                                        // world lines (WorldStage::drawMesh / drawMeshBlended draw it as lines: a grid on the ground)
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

// One piece of text drawn by Canvas2D::drawText (kept per frame for devtools: MCP `ui_text`).
struct UITextItem {
    float x = 0.0f, y = 0.0f;
    std::string text;
    bool screen = false; // drawn on the hud (Renderer::hud), in its canvas's pixels
};

// How the picture stage (B1) filters the main sub-viewport as it scales it up to the window.
enum class Upscale {
    Nearest,     // hard square pixels (the default)
    SmoothPixel, // hard pixels whose edges blend over one screen pixel (t3ssel8r): no uneven pixel
                 // widths at fractional scales, and sub-pixel shifts move the picture smoothly
};

// A vertex of Renderer::drawTriangles: UI pixels, straight colour, texture coordinates.
struct Vertex2D {
    glm::vec2 pos{0.0f};
    glm::vec4 colour{1.0f};
    glm::vec2 uv{0.0f};
};

// The main sub-viewport (the frame, A) as the viewport (B) shows it: the part shown and the upscale.
// The camera that owns the frame sets it each frame (the pixel camera, pixel_camera.h: its zoom by sub-rectangle and the
// sub-texel shift that hides its snap); its size comes from the frame-size hook (setFrameSizeHook) and
// its storage from reserveTarget. Renderer::setMainSubViewport; beginFrame resets it to the default:
// the whole frame, nearest.
struct MainSubViewport {
    // The part of the frame shown: x, y (from the top, like the UI), w, h in frame pixels. Fractions
    // shift the picture by part of a pixel. w or h <= 0: the whole frame.
    glm::vec4 shown{0.0f};
    Upscale upscale = Upscale::Nearest;
};

// The 2D stages (docs/design/RENDER_PIPELINE.md), where a Canvas2D draws.
enum class Canvas2DStage : std::uint8_t {
    Pixel2D,     // A4: the sub-viewport's 2D canvas (uiSize), in its pixels, scaled up with the picture (pixel-art menus)
    Overlays,    // B6.5: things anchored to the world (health bars, prompts, bubbles) on the hud's canvas, under it
    Hud,         // B7: the viewport's crisp 2D, drawn after the upscale on a canvas of its own (setScreenCanvas);
                 // it ignores what the blit does (zoom, sub-pixel shifts)
    ScreenDebug, // C2: the debug target's 2D (engine only: handed to the setScreenDebug hook, never to a game)
};

class Renderer;
class EditorOverlay; // dangine/editor/overlay.h (the editor library only)
class DebugTarget;   // engine/src/render/debug_target.h (the engine only)
class SkyStage;
class WorldStage;
class SpriteStage;

// A 2D stage's canvas: Renderer::pixel2d() (A4) or Renderer::hud() (B7). Every 2D draw names its stage
// by the canvas it is given; there is no global switch. In UI pixels, origin top-left. Text is ASCII
// (stb_easy_font), about 6 px per character and 12 px per line; a newline starts a new line. Draws
// are layered in call order. Cheap to copy; valid while its renderer lives.
class Canvas2D {
public:
    void drawRect(float x, float y, float w, float h, const glm::vec4& color) const;
    // `scale`: each of the text's pixels as a square of that many canvas pixels (whole numbers keep it crisp).
    void drawText(float x, float y, std::string_view text, const glm::vec4& color, float scale = 1.0f) const;
    // A textured quad (held weapons, item icons): alpha is a cut-out, `tint` multiplies.
    void drawImage(TextureHandle texture, float x, float y, float w, float h,
                   const glm::vec4& uvRect = {0.0f, 0.0f, 1.0f, 1.0f}, const glm::vec4& tint = glm::vec4(1.0f)) const;
    // drawImage with the texture's alpha blended (straight alpha) instead of cut out: anti-aliased
    // pictures such as a Blend2D canvas.
    void drawImageBlended(TextureHandle texture, float x, float y, float w, float h,
                          const glm::vec4& uvRect = {0.0f, 0.0f, 1.0f, 1.0f}, const glm::vec4& tint = glm::vec4(1.0f)) const;
    // Free-form triangles (a UI library's geometry): three `indices` into `vertices` per triangle, moved
    // by `offset`. Textured when `texture` is set, its alpha blended; colours straight (not premultiplied).
    void drawTriangles(TextureHandle texture, std::span<const Vertex2D> vertices, std::span<const int> indices,
                       glm::vec2 offset = {}) const;
    // Clips the draws that follow on this canvas to a rectangle in its pixels (x, y, w, h; w or h <= 0:
    // no clip). Each canvas starts a frame unclipped.
    void setClip(const glm::vec4& rect) const;
    // The canvas in its own pixels: pixel 2d: uiSize(); hud: screenCanvas(), or when none is set the
    // window pixels it was last drawn over.
    glm::vec2 size() const;
    Canvas2DStage stage() const { return stage_; }
    Renderer& renderer() const { return *renderer_; }

private:
    friend class Renderer;
    Canvas2D(Renderer& renderer, Canvas2DStage stage) : renderer_(&renderer), stage_(stage) {}
    Renderer* renderer_;
    Canvas2DStage stage_;
};

// What Renderer::setScreenDebug's hook draws on (C2): the debug target's canvas (Canvas2DStage::
// ScreenDebug: the engine's 2D batch, rectangles and its own text, as the hud's) at the target's full
// resolution, `size` its pixels (window pixels, or the studio view's; origin top-left), and where the
// whole frame lies in them (`frame`: x, y from the top, w, h, fractional: the zoom's sub-rectangle and
// the sub-pixel shift included), so a clip-space point of the frame (viewProjection() * world) maps to
// x = frame.x + (ndc.x / 2 + 0.5) * frame.z, y = frame.y + (0.5 - ndc.y / 2) * frame.w. `textScale`:
// the drawText scale that reads on this screen (a whole number: 2 x the window's pixel density).
struct ScreenDebugFrame {
    Canvas2D canvas;
    glm::vec2 size{0.0f};
    glm::vec4 frame{0.0f};
    float textScale = 1.0f;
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
    // Sprites drawn by the sprites stage (A3, every sub-viewport); smooth sprites (B2) count in smoothSprites.
    std::uint32_t sprites = 0;
    std::uint32_t blendedMeshes = 0; // alpha-blended meshes (WorldStage::drawMeshBlended) drawn this frame
    // The 2D stages' vertices this frame: pixel2d() (A4) and hud() (B7).
    std::uint32_t pixel2dVertices = 0, hudVertices = 0, overlayVertices = 0; // overlayVertices: overlays()
    std::uint32_t subViewports = 0; // sub-viewports rendered this frame besides the main one (beginSubViewport)
    std::uint32_t debugItems = 0;   // wires drawn into the debug target (C1, drawDebugWire) this frame
    // The smooth sprites stage (B2, SpriteStyle::smooth): sprites drawn on it; the window pixels the tracked
    // ones (SpriteStyle::tracked) covered, counted by the GPU a frame or two late (behind the world:
    // fewer); where the first tracked sprite's point and the world's origin landed, picture pixels
    // from its bottom-left (fractional).
    std::uint32_t smoothSprites = 0;
    std::uint32_t trackedPixels = 0;
    glm::vec2 trackedAt{0.0f}, worldOriginAt{0.0f};
    glm::ivec2 smoothLayerSize{0}; // its target, window pixels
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
    // Drawn by the smooth sprites stage (B2), not into the frame: its own pass at the window's
    // resolution after the upscale, at the point given (renderSystem snaps it to the texels only at
    // rest), its art still at the world's texel size, hidden pixel by pixel where the world frame's
    // depth is nearer, drawn far to near. Without an upscale (no picture) it is drawn with the other
    // sprites (A3). Pixelcam's games put their moving agents here.
    bool smooth = false;
    bool tracked = false; // the renderer reports where it landed and its pixels (RenderStats): the player
};

// GPU resources alive right now (meshes and textures the renderer created and not yet destroyed),
// with their estimated GPU memory: vertex + index bytes, and texels x 4 (x 4/3 with mipmaps).
struct ResourceStats {
    std::uint32_t meshes = 0, textures = 0;
    std::uint64_t meshBytes = 0, textureBytes = 0;
};

class Renderer {
public:
    virtual ~Renderer() = default;

    virtual void clear(const glm::vec4& color) = 0;
    // Animated diagnostic pattern (palette bands, checker, moving disc, 1px border).
    virtual void drawTestPattern(float timeSeconds) = 0;

    // The stages a game draws 3D into, as handles (docs/design/RENDER_PIPELINE.md, typed stage handles):
    // the only way in. The 2D stages are Canvas2Ds: pixel2d() (A4) and hud() (B7), below.
    //   r.sky().draw(sky);  r.world().drawMesh(mesh, tex, model);  r.sprites().drawSprite(tex, at, size);
    SkyStage sky();         // A1
    WorldStage world();     // A2
    SpriteStage sprites();  // A3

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
    // Contrast of the shown picture (the world frame as it is upscaled, and the smooth sprites stage; not the UI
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

    // How this frame is shown (see MainSubViewport); beginFrame resets it to the default.
    // mainSubViewport() is the current setting (between frames: the frame on screen).
    virtual void setMainSubViewport(const MainSubViewport& /*settings*/) {}
    virtual MainSubViewport mainSubViewport() const { return {}; }

    // The 2D stages' canvases (Canvas2D): pixel2d() is A4, in the sub-viewport's pixels; hud() is B7,
    // the viewport's crisp 2D over the upscaled picture; overlays() is the stage just under the hud, on
    // the same canvas: what is anchored to the world (health bars, prompts, speech bubbles), so the
    // true HUD always covers it. Pick the one the drawing belongs to.
    Canvas2D pixel2d() { return Canvas2D(*this, Canvas2DStage::Pixel2D); }
    Canvas2D overlays() { return Canvas2D(*this, Canvas2DStage::Overlays); }
    Canvas2D hud() { return Canvas2D(*this, Canvas2DStage::Hud); }
    // The hud's canvas size in its own pixels, mapped onto the shown picture (keep its aspect that of
    // the picture). 0 x 0: the picture's size in window pixels. Kept across frames.
    virtual void setScreenCanvas(glm::vec2 /*size*/) {}
    virtual glm::vec2 screenCanvas() const { return {0.0f, 0.0f}; }

    // Reads back the window as presented (picture, screen layer, ImGui): ask with requestWindowRead,
    // the next endFrame reads it before presenting, then take it (RGBA8, top row first; false until
    // then). Slow: tools and tests only (numbers from pixels without saving an image).
    virtual void requestWindowRead() {}
    virtual bool takeWindowRead(int& /*w*/, int& /*h*/, std::vector<std::uint8_t>& /*rgba*/) { return false; }

    // Any texture (createTexture or createSubViewport) as an ImGui texture id. 0 if unknown.
    virtual std::uintptr_t imguiTexture(TextureHandle /*texture*/) const { return 0; }
    // ImGui images added to `drawList` (an ImDrawList*) after `on` are sampled nearest, no mipmaps
    // (pixel art at any size: shrunk too), until `off`.
    virtual void imguiNearest(void* /*drawList*/, bool /*on*/) {}

    // Sub-viewports (A in docs/design/RENDER_PIPELINE.md): a camera's picture at its own resolution, in
    // a colour texture of its own (with depth), drawn with the stages sky, world and sprites. The frame
    // (beginFrame) is the main one; a game makes others for a minimap, a mirror or a portrait and draws
    // their texture on the hud; the editor's thumbnails and asset viewer are sub-viewports. Its texture
    // is an ordinary texture (Canvas2D::drawImage, imguiTexture; destroyTexture frees it), rows
    // bottom-up like frameTexture: show it with uv0 (0, 1), uv1 (1, 0) in ImGui, or uvRect (0, 1, 1, 0).
    virtual TextureHandle createSubViewport(int /*width*/, int /*height*/) { return 0; }
    // Between beginSubViewport and endSubViewport, the 3D calls (setCamera, setFog, setLightLevels,
    // setScatterLights, clearViewport, drawSky, drawMesh, drawSprite) draw into `subViewport`, which
    // is cleared to `clearColor` (depth too) with the viewport covering it and wireframe off.
    // The 2D canvases (pixel2d, hud) and overlay meshes still go to the frame. Call during the game's
    // onRender, before or after the scene: the frame's camera, fog, light levels, scatter lights,
    // viewport, wireframe and queued sprites are kept and restored by endSubViewport. No nesting.
    // Returns false (and draws nothing into it) if `subViewport` is not one; misuse trips a guard.
    // `keep`: its picture is kept (only depth is cleared): a second pass over what is there (the bench's
    // full-resolution helpers over an upscaled pixel picture).
    virtual bool beginSubViewport(TextureHandle /*subViewport*/, const glm::vec4& /*clearColor*/, bool /*keep*/ = false) { return false; }
    virtual void endSubViewport() {}
    // A sub-viewport's picture scaled up into another, the way the main sub-viewport is placed into B
    // (a pixel sub-viewport shown at window size: pixelcam::pixelView): the part `shown` of `source`
    // (its pixels, from the top-left, fractional: MainSubViewport::shown) fills `target`, nearest or
    // smooth pixel, with the frame's contrast. Both made by createSubViewport. Group A's: during the
    // frame, outside beginSubViewport / endSubViewport. False (nothing drawn) when either is not one.
    // `blend`: laid over what `target` holds by the source's alpha (a source cleared see-through),
    // else it replaces it.
    virtual bool upscaleSubViewport(TextureHandle /*source*/, const glm::vec4& /*shown*/, Upscale /*filter*/, TextureHandle /*target*/,
                                    bool /*blend*/ = false) {
        return false;
    }
    // Reads a texture back as RGBA8, top row first (render textures are flipped for you). Slow:
    // tools and tests only.
    virtual bool readTexture(TextureHandle /*texture*/, int& /*width*/, int& /*height*/,
                             std::vector<std::uint8_t>& /*rgba*/) { return false; }
    // World meshes and sprites as lines (debug); the 2D overlay and the sky stay solid.
    // Applies to 3D draws after the call, so it can differ per viewport within a frame.
    virtual void setWireframe(bool /*on*/) {}
    // Debug: count the tracked sprites' pixels (GPU queries) and read the world's depth under the
    // tracked point back each frame (RenderStats' tracked fields). Off: the readback stalls the frame.
    virtual void setSmoothProbe(bool /*on*/) {}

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

    // The viewport (B in docs/design/RENDER_PIPELINE.md): the picture as the game shows it, at the scene
    // area's size in window pixels: the picture (the main sub-viewport as setMainSubViewport shows it:
    // the shown part, nearest or smooth pixel, a pixel camera's sub-texel shift), smooth sprites and the
    // hud (B1, B2, B7). Every frame with a viewport renders into it; the engine copies it into the
    // window with the debug target (C) and the editor target (D) over it; neither is ever drawn into it.
    // Rows bottom-up (ImGui uv0 (0, 1), uv1 (1, 0)). The id
    // stays the same across resizes.
    virtual std::uintptr_t viewportTexture() const { return 0; }
    // The viewport as shown, for an app that shows it itself (App::showsFrame: the studio's 3D view):
    // viewportTexture with the debug target (C) and the editor target (D) over it on frames that draw
    // either; viewportTexture itself otherwise (no copy). Take the id each frame. Rows bottom-up, like viewportTexture.
    virtual std::uintptr_t displayTexture() const { return viewportTexture(); }


    virtual RenderStats lastFrameStats() const = 0;
    virtual ResourceStats resourceStats() const = 0;
    virtual int targetWidth() const = 0;
    virtual int targetHeight() const = 0;
    virtual glm::vec2 uiSize() const = 0; // pixel2d()'s canvas size in UI pixels (about 400 lines, scaled up by a whole number)
    // The window pixels the hud (setScreenCanvas) was last drawn over; 0 before it was drawn.
    // Its canvas pixel is screenLayerPixels() / screenCanvas() window pixels.
    virtual glm::vec2 screenLayerPixels() const { return glm::vec2(0.0f); }
    virtual std::string apiInfo() const = 0; // e.g. "OpenGL 4.6 ... / Adreno ..."

private:
    // The game's 3D stages' draws, reached through their handles only (SkyStage, WorldStage, SpriteStage:
    // their calls are documented there).
    friend class SkyStage;
    friend class WorldStage;
    friend class SpriteStage;
    virtual void drawSky(const SkySettings& sky) = 0;
    virtual void drawMesh(MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& tint) = 0;
    virtual void drawMeshDithered(MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& tint, float coverage) {
        if (coverage > 0.0f) drawMesh(mesh, texture, model, tint);
    }
    virtual void drawMeshLit(MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& tint, float coverage) {
        drawMeshDithered(mesh, texture, model, tint, coverage);
    }
    // A backend without blending falls back to the dither.
    virtual void drawMeshBlended(MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& tint, float opacity, bool lit) {
        if (lit) drawMeshLit(mesh, texture, model, tint, opacity);
        else drawMeshDithered(mesh, texture, model, tint, opacity);
    }
    virtual void drawSprite(TextureHandle texture, const glm::vec3& position, glm::vec2 size, const glm::vec4& uvRect,
                            const glm::vec4& tint, const SpriteStyle& style) = 0;
    // The debug target (C), reached through DebugTarget only (engine/src/render/debug_target.h: the
    // engine's debug drawing; a game draws debug with debug:: and draw::).
    friend class DebugTarget;
    virtual void drawDebugWire(MeshHandle /*mesh*/, const glm::mat4& /*model*/, const glm::vec4& /*color*/, MeshHandle /*edges*/) {}
    virtual void setScreenDebug(std::function<void(const ScreenDebugFrame&)> /*draw*/) {}

    // The editor overlay (D1), reached through EditorOverlay only (dangine/editor/overlay.h, which only
    // the editor library exports): a game cannot draw into the editor target.
    friend class EditorOverlay;
    virtual void editorMesh(MeshHandle /*mesh*/, const glm::mat4& /*model*/, const glm::vec4& /*color*/) {}
    virtual void editorMeshTextured(MeshHandle mesh, TextureHandle /*texture*/, const glm::mat4& model, const glm::vec4& color) { editorMesh(mesh, model, color); }
    virtual void editorWire(MeshHandle /*mesh*/, const glm::mat4& /*model*/, const glm::vec4& /*color*/, MeshHandle /*edges*/) {}

protected:
    // The 2D stages' draws, reached through Canvas2D only.
    friend class Canvas2D;
    virtual void drawRect2D(Canvas2DStage stage, float x, float y, float w, float h, const glm::vec4& color) = 0;
    virtual void drawText2D(Canvas2DStage stage, float x, float y, std::string_view text, const glm::vec4& color, float scale) = 0;
    virtual void drawImage2D(Canvas2DStage stage, TextureHandle texture, float x, float y, float w, float h, const glm::vec4& uvRect,
                             const glm::vec4& tint, bool blended) = 0;
    virtual void drawTriangles2D(Canvas2DStage /*stage*/, TextureHandle /*texture*/, std::span<const Vertex2D> /*vertices*/,
                                 std::span<const int> /*indices*/, glm::vec2 /*offset*/) {}
    virtual void setClip2D(Canvas2DStage /*stage*/, const glm::vec4& /*rect*/) {}
    // For a backend: a stage's canvas (the C2 one it hands the screen debug hook), and that canvas's
    // size while the hook runs (Canvas2D::size).
    Canvas2D canvas2D(Canvas2DStage stage) { return Canvas2D(*this, stage); }
    glm::vec2 screenDebugCanvas_{0.0f};
};

// A1, the sky stage: r.sky().
class SkyStage {
public:
    // Fills the background with the sky as seen from the current camera. Call after setCamera and
    // before any geometry (it does not write depth). Perspective cameras only: it draws nothing for an
    // orthographic one (use clearViewport).
    void draw(const SkySettings& sky) const { r_->drawSky(sky); }

private:
    friend class Renderer;
    explicit SkyStage(Renderer& r) : r_(&r) {}
    Renderer* r_;
};

// A2, the world stage: r.world(). Meshes in the current camera and viewport.
class WorldStage {
public:
    // `tint` multiplies the mesh's vertex colours: use it to light moving objects (e.g. with
    // sampleGridLight at their position).
    void drawMesh(MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& tint = glm::vec4(1.0f)) const {
        r_->drawMesh(mesh, texture, model, tint);
    }
    // drawMesh with only `coverage` (0..1) of its pixels drawn, in a fixed 4x4 ordered-dither pattern
    // on the screen: see-through without blending or sorting (placement ghosts, fading props). 1 is
    // drawMesh.
    void drawMeshDithered(MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& tint, float coverage) const {
        r_->drawMeshDithered(mesh, texture, model, tint, coverage);
    }
    // drawMeshDithered lit by the world light and the scene lights whatever the mesh's own `lit`
    // (moving models on a level lit by its environment: the sun on their faces, as the tiles').
    void drawMeshLit(MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& tint = glm::vec4(1.0f),
                     float coverage = 1.0f) const {
        r_->drawMeshLit(mesh, texture, model, tint, coverage);
    }
    // Truly see-through: alpha blended at `opacity` (0..1) over what lies behind it (water, glass).
    // Queued, then drawn after this view's solid meshes and sprites, farthest first, without writing
    // depth; casts no shadow. `lit`: as drawMeshLit.
    void drawMeshBlended(MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& tint, float opacity,
                         bool lit = false) const {
        r_->drawMeshBlended(mesh, texture, model, tint, opacity, lit);
    }

private:
    friend class Renderer;
    explicit WorldStage(Renderer& r) : r_(&r) {}
    Renderer* r_;
};

// A3, the sprites stage: r.sprites(). (A sprite with SpriteStyle::smooth goes to B6, the smooth
// sprites stage, when the game has one: pixelcam's.)
class SpriteStage {
public:
    // Billboard sprite: by default (Doom-style) an upright quad standing on `position` (bottom centre),
    // turned about the vertical axis to face the camera; `style` picks another facing, a depth offset
    // and a white flash (SpriteStyle). Uses the texture's alpha as a cut-out and gets the same fog and
    // light bands as the world. `uvRect` = (u0, v0, u1, v1) selects a frame of a sprite sheet (see
    // spriteFrame). Drawn at the end of the frame, or of the view (when the viewport, camera or
    // wireframe changes).
    void drawSprite(TextureHandle texture, const glm::vec3& position, glm::vec2 size, const glm::vec4& uvRect = {0.0f, 0.0f, 1.0f, 1.0f},
                    const glm::vec4& tint = glm::vec4(1.0f), const SpriteStyle& style = {}) const {
        r_->drawSprite(texture, position, size, uvRect, tint, style);
    }

private:
    friend class Renderer;
    explicit SpriteStage(Renderer& r) : r_(&r) {}
    Renderer* r_;
};

inline SkyStage Renderer::sky() { return SkyStage(*this); }
inline WorldStage Renderer::world() { return WorldStage(*this); }
inline SpriteStage Renderer::sprites() { return SpriteStage(*this); }

inline void Canvas2D::drawRect(float x, float y, float w, float h, const glm::vec4& color) const {
    renderer_->drawRect2D(stage_, x, y, w, h, color);
}
inline void Canvas2D::drawText(float x, float y, std::string_view text, const glm::vec4& color, float scale) const {
    renderer_->drawText2D(stage_, x, y, text, color, scale);
}
inline void Canvas2D::drawImage(TextureHandle texture, float x, float y, float w, float h, const glm::vec4& uvRect,
                                const glm::vec4& tint) const {
    renderer_->drawImage2D(stage_, texture, x, y, w, h, uvRect, tint, false);
}
inline void Canvas2D::drawImageBlended(TextureHandle texture, float x, float y, float w, float h, const glm::vec4& uvRect,
                                       const glm::vec4& tint) const {
    renderer_->drawImage2D(stage_, texture, x, y, w, h, uvRect, tint, true);
}
inline void Canvas2D::drawTriangles(TextureHandle texture, std::span<const Vertex2D> vertices, std::span<const int> indices,
                                    glm::vec2 offset) const {
    renderer_->drawTriangles2D(stage_, texture, vertices, indices, offset);
}
inline void Canvas2D::setClip(const glm::vec4& rect) const { renderer_->setClip2D(stage_, rect); }
inline glm::vec2 Canvas2D::size() const {
    if (stage_ == Canvas2DStage::Pixel2D) return renderer_->uiSize();
    if (stage_ == Canvas2DStage::ScreenDebug) return renderer_->screenDebugCanvas_;
    const glm::vec2 c = renderer_->screenCanvas();
    return c.x > 0.0f && c.y > 0.0f ? c : renderer_->screenLayerPixels();
}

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
