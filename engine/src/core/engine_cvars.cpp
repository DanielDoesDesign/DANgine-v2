// The engine's own cvars (engine_cvars.h).
#include "core/engine_cvars.h"

namespace dangine {

EngineCVars registerEngineCVars() {
    CVarRegistry& r = cvars();
    EngineCVars cv{};

    cv.width = r.add("r_width", "320", "internal (low-res) render width (ignored while r_fit is 1)");
    cv.height = r.add("r_height", "400", "internal render height in lines (textures stay chunky at any value)");
    cv.vsync = r.add("r_vsync", "1", "wait for vertical sync");
    cv.integerScale = r.add("r_integer_scale", "0", "upscale by whole numbers only (crisp pixels, may leave borders)");
    cv.fit = r.add("r_fit", "1", "internal width follows the window aspect so the image fills the screen");
    cv.uiScale = r.add("ui_scale", "0", "2D overlay pixel size (0 = auto: about 400 UI lines, never below 1 pixel)");
    cv.fullscreen = r.add("r_fullscreen", "0", "borderless fullscreen on the current display (F11 / Alt+Enter)");
    cv.overlay = r.add("dev_overlay", "0", "show the developer overlay (F1); for this run only, never saved");
    cv.mcpEnable = r.add("mcp_enable", "1", "run the MCP dev server", CVAR_LATCHED);
    cv.mcpPort = r.add("mcp_port", "7777", "MCP dev server port on 127.0.0.1", CVAR_LATCHED);
    cv.controlTimeout = r.add("mcp_control_timeout", "30", "seconds without MCP activity before control returns to you (0 = never)");

    cv.conPause = r.add("con_pause", "1", "the game pauses while the console is open (LimboConsole's pause_when_open)");
    r.add("con_height", "0.9", "the console's height, a share of the window");
    r.add("con_opacity", "0.9", "the console's background opacity");
    r.add("con_font_size", "20", "console text size in pixels");

    cv.wireframe = r.add("r_wireframe", "0", "draw the world as lines (debug)");
    cv.smoothProbe = r.add("r_smooth_probe", "0", "debug: the smooth sprites stage counts the player's pixels and reads the world's depth under it (r_player_pixels, r_probe_*); costs a GPU stall per frame");
    r.add("r_show_collision", "0", "debug: draw the collision shapes near the camera as lines (orange solids, green terrain)");
    cv.lightBands = r.add("r_light_bands", "8", "light and fog bands (0 = smooth)");
    cv.brightness = r.add("r_brightness", "1.0", "brightness of the 3D scene (gamma; 1 = as made, higher lifts the shadows)");
    cv.contrast = r.add("r_contrast", "1.0", "contrast of the shown picture (world and smooth sprites, not the UI): 1 = as made, higher pushes colours from mid-grey");
    r.add("r_haze", "1", "0 = no height haze or light scattering (distance fog stays)");
    r.add("r_cull", "1", "skip level meshes (terrain chunks, dungeon parts, blocks) outside the view; 0 draws them all");
    r.add("r_fov", "75", "vertical field of view in degrees");
    cv.aniso = r.add("r_aniso", "1", "anisotropic filtering samples (1 = off; blurs everything on some drivers)");
    cv.lodBias = r.add("r_lod_bias", "-1", "mipmap bias: negative keeps distant textures crisp (0 = smoothest)");
    cv.mipmaps = r.add("r_mipmaps", "1", "texture filtering: 1 = mipmaps (calm at a distance), 0 = raw pixels (shimmer)");
    cv.showFps = r.add("r_fps", "1", "the frame rate as a number at the bottom right of the frame");

    r.add("in_mouse_sens", "0.0025", "mouse look: radians per mouse pixel");
    r.add("in_invert_y", "0", "mouse look: 1 = mouse up looks down");
    r.add("pl_max_slope", "45", "player: steepest wall, ramp or block slope walked on, degrees (steeper is a wall)");
    r.add("pl_max_slope_terrain", "90", "player: steepest terrain slope walked on, degrees (90: any)");

    cv.perfMinFps = r.add("perf_min_fps", "30", "report when a second of play runs slower than this (0 = off)");
    cv.perfInterval = r.add("perf_interval", "60", "seconds between low-frame-rate reports, at least");
    return cv;
}

} // namespace dangine
