// Engine entry point and main loop.
#include "core/engine_state.h"
#include "audio/audio_backends.h"
#include <dangine/sound.h>
#include "render/debug_target.h"
#include "render/pipeline_guards.h"
#include <dangine/services.h>
#include "core/frame_timing.h"
#include "core/input_impl.h"
#include "core/jobs_internal.h"
#include "devtools/control.h"
#include "devtools/mcp_server.h"
#include "devtools/perf_watch.h"
#include <dangine/debug_draw.h>
#include <dangine/profiler.h>
#include <dangine/draw.h>
#include <dangine/devtools.h>
#include "devtools/script.h"
#include "devtools/tools.h"
#include "render/render_util.h"
#include "ui/relative_windows.h"
#include "ui/console_view.h"
#include "ui/control_indicator.h"
#include "ui/engine_menu_view.h"
#include "ui/overlay.h"
#include "ui/fps_counter.h"
#include "devtools/ui_items.h"
#include "devtools/watch.h"

#include <dangine/app.h>
#include <dangine/console.h>
#include <dangine/engine_menu.h>
#include <dangine/cvar.h>
#include <dangine/data_tables.h>
#include <dangine/tweaks.h>
#include <dangine/bindings.h>
#include <dangine/input_commands.h>
#include <dangine/reflect.h>
#include <dangine/files.h>
#include <dangine/imgui_look.h>
#include <dangine/log.h>
#include <dangine/render/stages.h>

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#define SDL_MAIN_HANDLED // the game owns main(); we only need SDL_SetMainReady
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <fstream>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dangine {
namespace {

struct EngineCVars {
    CVar* width;
    CVar* height;
    CVar* vsync;
    CVar* integerScale;
    CVar* fit;
    CVar* uiScale;
    CVar* fullscreen;
    CVar* overlay;
    CVar* mcpEnable;
    CVar* mcpPort;
    CVar* controlTimeout;
};

EngineCVars registerEngineCVars() {
    CVarRegistry& r = cvars();
    return {
        r.add("r_width", "320", "internal (low-res) render width (ignored while r_fit is 1)"),
        r.add("r_height", "400", "internal render height in lines (textures stay chunky at any value)"),
        r.add("r_vsync", "1", "wait for vertical sync"),
        r.add("r_integer_scale", "0", "upscale by whole numbers only (crisp pixels, may leave borders)"),
        r.add("r_fit", "1", "internal width follows the window aspect so the image fills the screen"),
        r.add("ui_scale", "0", "2D overlay pixel size (0 = auto: about 400 UI lines, never below 1 pixel)"),
        r.add("r_fullscreen", "0", "borderless fullscreen on the current display (F11 / Alt+Enter)"),
        r.add("dev_overlay", "0", "show the developer overlay (F1); for this run only, never saved"),
        r.add("mcp_enable", "1", "run the MCP dev server", CVAR_LATCHED),
        r.add("mcp_port", "7777", "MCP dev server port on 127.0.0.1", CVAR_LATCHED),
        r.add("mcp_control_timeout", "30", "seconds without MCP activity before control returns to you (0 = never)"),
    };
}

void registerEngineCommands(EngineState& e) {
    Console& c = console();
    c.addCommand("help", "help [command]: list commands, or show one command's help", [](const Console::Args& a, std::string& out) {
        if (a.size() > 1) {
            for (const auto& [name, help] : console().commandList())
                if (name == a[1]) return void(out += std::format("{}: {}\n", name, help));
            if (const auto al = console().aliases().find(a[1]); al != console().aliases().end())
                return void(out += std::format("{} is an alias of '{}'\n", a[1], al->second));
            if (const CVar* v = cvars().find(a[1])) return void(out += std::format("{} (cvar) = \"{}\": {}\n", v->name, v->value, v->description));
            return void(out += std::format("no command '{}'\n", a[1]));
        }
        for (const auto& [name, help] : console().commandList()) {
            out += std::format("{:12} {}\n", name, help);
        }
        out += "Type a cvar name to see it, 'name value' to set it; 'cvar_list' lists cvars.\n";
    });
    // LimboConsole's built-ins (the Squadfare source's console): commands, aliases, scripts.
    c.addCommand("commands", "list every command's name", [](const Console::Args&, std::string& out) {
        std::string line;
        for (const auto& [name, help] : console().commandList()) {
            if (line.size() + name.size() > 100) out += line + "\n", line.clear();
            line += name + "  ";
        }
        out += line + "\n";
    });
    c.addCommand("alias", "alias <name> <command line>: a new name for a command line (the words typed after it are appended)",
                 [](const Console::Args& a, std::string& out) {
                     if (a.size() < 3) return void(out += "usage: alias <name> <command line>\n");
                     std::string line;
                     for (std::size_t i = 2; i < a.size(); ++i) line += (i > 2 ? " " : "") + a[i];
                     console().addAlias(a[1], line);
                     out += std::format("alias {} = '{}'\n", a[1], line);
                 });
    c.addCommand("unalias", "unalias <name>: remove an alias", [](const Console::Args& a, std::string& out) {
        if (a.size() < 2 || !console().aliases().contains(a[1])) return void(out += "no such alias\n");
        console().removeAlias(a[1]);
        out += std::format("alias {} removed\n", a[1]);
    });
    c.addCommand("aliases", "list the aliases", [](const Console::Args&, std::string& out) {
        for (const auto& [name, line] : console().aliases()) out += std::format("{:12} {}\n", name, line);
    });
    c.addCommand("exec", "exec <file>: run a console script (one command per line, # comments), from the game's folder",
                 [](const Console::Args& a, std::string& out) {
                     if (a.size() < 2) return void(out += "usage: exec <file>\n");
                     if (!console().execFile(a[1], out)) out += std::format("cannot open {}\n", a[1]);
                 });
    c.addCommand("clear", "clear the console window", [](const Console::Args&, std::string&) { consoleView().clear(); });
    c.addCommand("erase_history", "forget the console's command history (and its saved file)",
                 [](const Console::Args&, std::string& out) {
                     consoleView().eraseHistory();
                     out += "history erased\n";
                 });
    c.addCommand("fullscreen", "toggle fullscreen (r_fullscreen)", [](const Console::Args&, std::string& out) {
        cvars().set("r_fullscreen", cvars().find("r_fullscreen")->asBool() ? "0" : "1");
        out += std::format("fullscreen {}\n", cvars().find("r_fullscreen")->asBool() ? "on" : "off");
    });
    c.addCommand("vsync", "vsync [0|1]: show or set vertical sync (r_vsync)", [](const Console::Args& a, std::string& out) {
        if (a.size() > 1) cvars().set("r_vsync", a[1]);
        out += std::format("vsync {}\n", cvars().find("r_vsync")->asBool() ? "on" : "off");
    });
    c.addAlias("exit", "quit"); // limbo_console.cfg's
    c.addAlias("source", "exec");
    c.addAlias("usage", "help");
    c.addCommand("echo", "print the arguments", [](const Console::Args& a, std::string& out) {
        for (std::size_t i = 1; i < a.size(); ++i) {
            out += a[i] + (i + 1 < a.size() ? " " : "");
        }
        out += '\n';
    });
    c.addCommand("cvar_list", "list all cvars", [](const Console::Args&, std::string& out) {
        for (const CVar* v : cvars().list()) {
            out += std::format("{:18} \"{}\"  {}\n", v->name, v->value, v->description);
        }
    });
    c.addCommand("set", "set <cvar> <value>", [](const Console::Args& a, std::string& out) {
        if (a.size() < 3) {
            out += "usage: set <cvar> <value>\n";
            return;
        }
        out += console().exec(std::format("{} \"{}\"", a[1], a[2]));
    });
    c.addCommand("quit", "exit the engine", [&e](const Console::Args&, std::string& out) {
        e.quit = true;
        out += "quitting\n";
    });
    c.addCommand("release", "take control back from Claude (same as F2)",
                 [&e](const Console::Args&, std::string& out) {
                     auto change = control::release(e.control, e.realTime, "taken back by user");
                     notifyControlChange(e, static_cast<int>(change));
                     out += change == control::Change::Released ? "control returned to you\n"
                                                                : "you already have control\n";
                 });
    c.addCommand("pause", "toggle pause (or 'pause 0|1')", [&e](const Console::Args& a, std::string& out) {
        e.paused = a.size() > 1 ? (a[1] != "0") : !e.paused;
        e.stepFrames = 0;
        out += e.paused ? "paused\n" : "running\n";
    });
    c.addCommand("r_window_size", "r_window_size <w> <h>: size the window in pixels (leaves fullscreen)",
                 [&e](const Console::Args& a, std::string& out) {
                     const int w = a.size() > 2 ? std::atoi(a[1].c_str()) : 0, h = a.size() > 2 ? std::atoi(a[2].c_str()) : 0;
                     if (w <= 0 || h <= 0) return void(out += "usage: r_window_size <w> <h>\n");
                     if (!e.window) return void(out += "no window yet\n");
                     if (cvars().find("r_fullscreen")->asBool()) cvars().set("r_fullscreen", "0");
                     SDL_SetWindowSize(e.window, w, h);
                     out += std::format("window {} x {}\n", w, h);
                 });
    c.addCommand("step", "advance N game frames while paused", [&e](const Console::Args& a, std::string& out) {
        int n = a.size() > 1 ? std::max(1, std::atoi(a[1].c_str())) : 1;
        e.paused = true;
        e.stepFrames += n;
        out += std::format("stepping {} frame(s)\n", n);
    });
}

struct CommandLine {
    std::vector<std::pair<std::string, std::string>> deferredCvars; // "+cvar value" for cvars not yet known
    std::string scriptPath;                                          // --script <file>
    bool scriptExit = false;                                         // --script-exit
    bool hidden = false;                                             // --hidden (tests: no window on screen)
    std::vector<std::string> named;                                  // every "+cvar" given (the saved engine settings leave them)
};

// --no-mcp, --script <file>, --script-exit, --hidden, +cvar value.
CommandLine parseCommandLine(int argc, char** argv) {
    CommandLine cl;
    auto& deferred = cl.deferredCvars;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--fullscreen") {
            cvars().set("r_fullscreen", "1");
        } else if (arg == "--no-mcp") {
            cvars().set("mcp_enable", "0");
        } else if (arg == "--script" && i + 1 < argc) {
            cl.scriptPath = argv[++i];
        } else if (arg == "--script-exit") {
            cl.scriptExit = true;
        } else if (arg == "--hidden") {
            cl.hidden = true;
        } else if (arg.size() > 1 && arg[0] == '+' && i + 1 < argc) {
            std::string name = arg.substr(1);
            std::string value = argv[++i];
            cl.named.push_back(name);
            if (cvars().set(name, value) == CVarRegistry::SetResult::Unknown) {
                deferred.emplace_back(std::move(name), std::move(value));
            }
        } else {
            log::warn("ignoring unknown argument: {}", arg);
        }
    }
    return cl;
}

} // namespace

namespace {
ScreenRect g_sceneRect; // where the frame was blitted (window pixels, top-left origin)
float g_alpha = 1.0f;    // frameAlpha(): the running engine's blend between ticks
FrameSizeHook g_frameSizeHook; // setFrameSizeHook
bool g_hiddenRun = false;      // hiddenRun
std::function<void()> g_drawFrame; // presentNow: the loop's render half, set while run() runs
bool g_inUpdate = false, g_presenting = false;
std::uint64_t g_lastPresent = 0;
} // namespace

ScreenRect sceneRect() { return g_sceneRect; }
void setFrameSizeHook(FrameSizeHook hook) { g_frameSizeHook = std::move(hook); }
bool hiddenRun() { return g_hiddenRun; }
float frameAlpha() { return g_alpha; }

bool presentNow() {
    if (!g_drawFrame || !g_inUpdate || g_presenting) return false;
    const std::uint64_t now = SDL_GetPerformanceCounter();
    if (g_lastPresent && static_cast<double>(now - g_lastPresent) < static_cast<double>(SDL_GetPerformanceFrequency()) / 60.0) return false;
    g_presenting = true;
    g_drawFrame();
    g_presenting = false;
    g_lastPresent = SDL_GetPerformanceCounter();
    return true;
}

int run(App& app, const AppConfig& config, int argc, char** argv) {
    reportRuntimeAssertsToStderr();
    EngineState e;
    e.app = &app;
    e.baseTitle = config.title;
    EngineCVars cv = registerEngineCVars();
    registerServiceCommands(); // the service locator (services.h), first: everything after may use it
    registerAudio();           // the audio service's backends, cvars and commands (audio.h)
    registerSoundEvents();     // sound events, emitters and music players (sound.h)
    registerEngineCommands(e);
    log::registerLogCommands(); // log ..., the HUD log's cvars (log.h)
    static std::string lastBreak; // the line the last log break paused on
    addStatus("engine", [&e] {
        nlohmann::json j{{"fps", std::round(static_cast<double>(e.stats.fps()) * 10.0) / 10.0}, {"frame", e.frameIndex}, {"game_time", std::round(e.gameTime * 100.0) / 100.0},
                         {"paused", e.paused}, {"console_open", consoleView().open()}, {"hidden", g_hiddenRun},
                         {"claude_in_control", e.control.controlled}};
        if (const std::string p = log::breakPattern(); !p.empty()) j["log_break"] = {{"pattern", p}, {"hits", log::breakHits()}};
        if (!lastBreak.empty()) j["last_break"] = lastBreak;
        return j;
    });
    console().addCommand("status", "status [section]: where things stand (engine, scene, log, the game's sections) as JSON; the MCP tool status",
                         [](const Console::Args& a, std::string& out) {
                             const nlohmann::json all = watches::statusSections();
                             if (a.size() > 1 && !all.contains(a[1])) return void(out += std::format("no section {}\n", a[1]));
                             out += (a.size() > 1 ? all[a[1]] : all).dump(1) + "\n";
                         });
    cvars().add("con_pause", "1", "the game pauses while the console is open (LimboConsole's pause_when_open)");
    cvars().add("con_height", "0.9", "the console's height, a share of the window");
    cvars().add("con_opacity", "0.9", "the console's background opacity");
    registerHitchWatches(e);
    prof::registerProfiler(); // prof_on, the profile tool
    debug::registerDebugDraw();
    render::registerStageCommands(); // r_stages (render/stages.h)
    watch("r_pixel2d_verts", [&e] { return e.renderer ? static_cast<double>(e.renderer->lastFrameStats().pixel2dVertices) : 0.0; },
          "the pixel 2d stage's vertices last frame (A4: 2D in the frame's pixels, Renderer::pixel2d)");
    watch("r_hud_verts", [&e] { return e.renderer ? static_cast<double>(e.renderer->lastFrameStats().hudVertices) : 0.0; },
          "the hud stage's vertices last frame (B7: crisp 2D over the picture, Renderer::hud)");
    watch("r_subviewports", [&e] { return e.renderer ? static_cast<double>(e.renderer->lastFrameStats().subViewports) : 0.0; },
          "sub-viewports rendered last frame besides the main one (A: thumbnails, the asset viewer, a game's minimap)");
    watch("r_debug_items", [&e] { return e.renderer ? static_cast<double>(e.renderer->lastFrameStats().debugItems) : 0.0; },
          "wires drawn into the debug target last frame (C1: draw.h's lines in one, the collision view's two)");
    console().addCommand("r_layers", "r_layers: the viewport (B), the debug target (C) and the editor target (D) as last drawn: B's size and hash, C's and D's drawn pixels (they are shown over B, never drawn into it)",
                         [&e](const Console::Args&, std::string& out) {
                             if (!e.renderer) return void(out += "no renderer\n");
                             const auto fnv = [](const std::vector<std::uint8_t>& bytes) {
                                 std::uint64_t h = 1469598103934665603ull;
                                 for (const std::uint8_t b : bytes) h = (h ^ b) * 1099511628211ull;
                                 return h;
                             };
                             CapturedImage b, c, d;
                             if (e.renderer->captureViewport(b)) out += std::format("B {} x {}, hash {:016x}\n", b.width, b.height, fnv(b.rgba));
                             else out += "B: no viewport rendered\n";
                             const auto drawn = [&](const char* name, bool got, const CapturedImage& t) {
                                 if (!got) return void(out += std::format("{}: nothing drawn last frame\n", name));
                                 std::size_t n = 0;
                                 for (std::size_t i = 3; i < t.rgba.size(); i += 4) n += t.rgba[i] > 0;
                                 out += std::format("{} {} x {}, {} pixels drawn\n", name, t.width, t.height, n);
                             };
                             drawn("C", e.renderer->captureDebug(c), c);
                             drawn("D", e.renderer->captureEditor(d), d);
                             // The display the app shows (the studio's 3D view): B with C and D over it, or B itself.
                             if (CapturedImage s; e.renderer->captureDisplay(s) && s.width == b.width && s.height == b.height) {
                                 std::size_t differ = 0;
                                 for (std::size_t i = 0; i + 3 < s.rgba.size(); i += 4)
                                     differ += s.rgba[i] != b.rgba[i] || s.rgba[i + 1] != b.rgba[i + 1] || s.rgba[i + 2] != b.rgba[i + 2];
                                 out += std::format("display: B + C + D, {} pixels differ from B\n", differ);
                             } else {
                                 out += "display: B itself (the window composites C and D straight over it)\n";
                             }
                         });
    watch("eng_ticks", [&e] { return static_cast<double>(e.ticksLastFrame); }, "game updates (ticks of 1/60 s) the last frame ran");
    watch("eng_alpha", [&e] { return static_cast<double>(e.alpha); }, "how far the last frame was between ticks (0..1; 1 paused)");
    const CommandLine cmdLine = parseCommandLine(argc, argv);
    g_hiddenRun = cmdLine.hidden;
    // Tests make no sound: hidden and scripted runs play on the simulated backend unless told otherwise.
    if ((cmdLine.hidden || !cmdLine.scriptPath.empty()) && std::ranges::find(cmdLine.named, "snd_backend") == cmdLine.named.end()) {
        cvars().set("snd_backend", AudioService::kDefaultBackend);
    }
    cvars().add("r_wireframe", "0", "draw the world as lines (debug)");
    cvars().add("r_smooth_probe", "0", "debug: the smooth sprites stage counts the player's pixels and reads the world's depth under it (r_player_pixels, r_probe_*); costs a GPU stall per frame");
    cvars().add("r_show_collision", "0", "debug: draw the collision shapes near the camera as lines (orange solids, green terrain)");
    const CVar* lightBands = cvars().add("r_light_bands", "8", "light and fog bands (0 = smooth)");
    const CVar* brightness = cvars().add("r_brightness", "1.0", "brightness of the 3D scene (gamma; 1 = as made, higher lifts the shadows)");
    const CVar* contrast = cvars().add("r_contrast", "1.0", "contrast of the shown picture (world and smooth sprites, not the UI): 1 = as made, higher pushes colours from mid-grey");
    cvars().add("r_haze", "1", "0 = no height haze or light scattering (distance fog stays)");
    cvars().add("r_cull", "1", "skip level meshes (terrain chunks, dungeon parts, blocks) outside the view; 0 draws them all");
    cvars().add("r_fov", "75", "vertical field of view in degrees");
    cvars().add("in_mouse_sens", "0.0025", "mouse look: radians per mouse pixel");
    cvars().add("in_invert_y", "0", "mouse look: 1 = mouse up looks down");
    cvars().add("pl_max_slope", "45", "player: steepest wall, ramp or block slope walked on, degrees (steeper is a wall)");
    cvars().add("pl_max_slope_terrain", "90", "player: steepest terrain slope walked on, degrees (90: any)");
    cvars().add("con_font_size", "20", "console text size in pixels");
    cvars().add("script_active", cmdLine.scriptPath.empty() ? "0" : "1",
                "1 when started with --script (games skip their title menu)", CVAR_READONLY);
    const CVar* showFps = cvars().add("r_fps", "1", "the frame rate as a number at the bottom right of the frame");    const CVar* perfMinFps = cvars().add("perf_min_fps", "30", "report when a second of play runs slower than this (0 = off)");
    const CVar* perfInterval = cvars().add("perf_interval", "60", "seconds between low-frame-rate reports, at least");
    PerfWatch perfWatch;
    int exitCode = 0;

    log::info("DANgine 0.1.0 starting ({})", config.title);
    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMEPAD)) {
        log::error("SDL_Init failed: {}", SDL_GetError());
        return 1;
    }
    log::info("SDL {}.{}.{}", SDL_VERSIONNUM_MAJOR(SDL_GetVersion()), SDL_VERSIONNUM_MINOR(SDL_GetVersion()),
              SDL_VERSIONNUM_MICRO(SDL_GetVersion()));

    e.renderer = createGLRenderer();
    e.window = SDL_CreateWindow(config.title.c_str(), config.windowWidth, config.windowHeight,
                                SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                    (cmdLine.hidden ? SDL_WINDOW_HIDDEN : 0) |
                                    (config.maximized && !cmdLine.hidden ? SDL_WINDOW_MAXIMIZED : 0));
    if (!e.window) {
        log::error("SDL_CreateWindow failed: {}", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    if (!e.renderer->init(e.window)) {
        log::error("renderer failed to initialise (OpenGL 4.6 core required)");
        e.renderer->shutdown();
        SDL_DestroyWindow(e.window);
        SDL_Quit();
        return 1;
    }
    e.renderer->setVsync(cv.vsync->asBool());
    DebugTarget::setScreenHook(*e.renderer, [&e, showFps](const ScreenDebugFrame& f) { // C2 screen debug, into the debug target
        debug::drawScreen(f.canvas, f.frame, f.textScale); // the labels and AI badges
        if (showFps->asBool()) drawFpsCounter(e, f.canvas, f.size, f.textScale);
    });
    const CVar* aniso = cvars().add("r_aniso", "1", "anisotropic filtering samples (1 = off; blurs everything on some drivers)");
    const CVar* lodBias = cvars().add("r_lod_bias", "-1", "mipmap bias: negative keeps distant textures crisp (0 = smoothest)");
    e.renderer->setAnisotropy(aniso->asFloat());
    const CVar* mipmaps = cvars().add("r_mipmaps", "1", "texture filtering: 1 = mipmaps (calm at a distance), 0 = raw pixels (shimmer)");
    e.renderer->setLodBias(lodBias->asFloat());
    e.renderer->setMipmaps(mipmaps->asBool());
    std::uint64_t anisoMod = aniso->modificationCount, lodMod = lodBias->modificationCount, mipMod = mipmaps->modificationCount;
    InputImpl& in = inputImpl();
    in.attach(e.window);
    std::uint64_t vsyncMod = cv.vsync->modificationCount;
    double frameResidual = 0.0; // see snapFrameTime
    const auto applyFullscreen = [&] {
        if (!SDL_SetWindowFullscreen(e.window, cv.fullscreen->asBool())) {
            log::warn("fullscreen change failed: {}", SDL_GetError());
        }
    };
    if (cv.fullscreen->asBool()) applyFullscreen();
    std::uint64_t fullscreenMod = cv.fullscreen->modificationCount;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    uiitems::install(); // every widget, each frame, for the MCP tools (ui_items, click by label)
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable; // tool windows (the level editor) dock
    static std::string layoutFile; // ImGui keeps the pointer
    if (!config.imguiLayoutFile.empty() && !cmdLine.hidden) layoutFile = executableDir() + "/" + config.imguiLayoutFile;
    ImGui::GetIO().IniFilename = layoutFile.empty() ? nullptr : layoutFile.c_str();
    relwin::install(); // floating windows kept as fractions of the game window (relative_windows.h)
    if (!e.renderer->imguiInit()) {
        log::error("ImGui backend init failed");
        return 1;
    }

    startEngineJobs(); // before onInit: games may submit jobs there
    registerCoreReflection(); // the engine's components for the inspector and the tweaks (reflect.h)
    registerEngineMenu(e); // before onInit: the engine's items come first, the app adds its own
    registerEngineLook(); // dev_theme / dev_font / dev_font_size, kept with the engine settings (imgui_look.h)
    setEngineMenuOpen(config.engineMenuOpen);
    if (!app.onInit(*e.renderer)) {
        log::error("App::onInit failed");
        e.quit = true;
    }
    if (cmdLine.scriptPath.empty()) loadEngineSettings(cmdLine.named); // the saved engine settings; scripted runs start clean
    // The console's greeting, saved history and autoexec.cfg (LimboConsole's); tests and scripts
    // (hidden or scripted runs) neither read nor write them.
    consoleView().start(config.title, !cmdLine.hidden && cmdLine.scriptPath.empty());
    for (const auto& [name, value] : cmdLine.deferredCvars) { // game cvars now exist
        if (cvars().set(name, value) == CVarRegistry::SetResult::Unknown) {
            log::warn("unknown cvar on command line: +{}", name);
        }
    }

    mcp::Server mcpServer;
    if (cv.mcpEnable->asBool()) {
        e.mcpPort = cv.mcpPort->asInt();
        e.mcpRunning = mcpServer.start(e.mcpPort, engineToolDefinitions());
    }
    ScriptRunner scripts;
    std::vector<std::pair<mcp::json, mcp::Server::Reply>> windowCaptures; // capture_frame window: true
    // console_exec with frames / until / then: the command ran; the reply waits for drawn frames.
    struct PendingExec {
        std::string out, then;
        mcp::json until;
        int frames = 0, maxFrames = 600, waited = 0;
        mcp::Server::Reply reply;
    };
    std::vector<PendingExec> pendingExecs;
    const mcp::Server::AsyncInvoker executor = [&](const std::string& name, const mcp::json& args,
                                                   mcp::Server::Reply reply) {
        applyToolControl(e, name, args);
        if (name == "capture_frame" && args.value("window", false)) { // answered after the next frame
            windowCaptures.push_back({args, std::move(reply)});
            e.renderer->requestWindowCapture();
            return;
        }
        if (name == "console_exec" && (args.contains("frames") || args.contains("until") || args.contains("then"))) {
            PendingExec p;
            const std::string command = args.value("command", "");
            log::info("] {}", command);
            p.out = console().exec(command);
            p.then = args.value("then", "");
            p.until = args.value("until", mcp::json());
            p.frames = std::clamp(args.value("frames", p.then.empty() || !p.until.is_null() ? 0 : 1), 0, 100000);
            p.maxFrames = std::clamp(args.value("max_frames", 600), 1, 100000);
            p.reply = std::move(reply);
            pendingExecs.push_back(std::move(p));
            return;
        }
        if (name != "run_script") {
            reply(runEngineTool(e, name, args));
            return;
        }
        std::string error;
        if (!scripts.start(e, args, [reply](const mcp::json& result) {
                reply(mcp::Protocol::textResult(result.dump(2), !result.value("passed", false)));
            }, error)) {
            reply(mcp::Protocol::textResult(error, true));
        }
    };

    if (!cmdLine.scriptPath.empty()) {
        std::string error;
        const bool exitAfter = cmdLine.scriptExit;
        auto onDone = [&e, &exitCode, exitAfter](const mcp::json& result) {
            const bool passed = result.value("passed", false);
            std::printf("%s\n", result.dump(2).c_str());
            exitCode = passed ? 0 : 1;
            if (exitAfter) e.quit = true;
        };
        if (!scripts.start(e, {{"file", cmdLine.scriptPath}}, onDone, error)) {
            log::error("--script: {}", error);
            exitCode = 2;
            if (exitAfter) e.quit = true;
        }
    }

    const std::uint64_t freq = SDL_GetPerformanceFrequency();
    const auto sceneArea = [&] { // the game's choice, clamped to the window; the whole window by default
        int ww = 0, wh = 0;
        SDL_GetWindowSizeInPixels(e.window, &ww, &wh);
        ScreenRect a = app.sceneArea();
        if (a.w < 1.0f || a.h < 1.0f) return ScreenRect{0.0f, 0.0f, static_cast<float>(ww), static_cast<float>(wh)};
        a.x = std::clamp(a.x, 0.0f, static_cast<float>(ww - 1));
        a.y = std::clamp(a.y, 0.0f, static_cast<float>(wh - 1));
        a.w = std::min(a.w, static_cast<float>(ww) - a.x);
        a.h = std::min(a.h, static_cast<float>(wh) - a.y);
        return a;
    };
    std::uint64_t last = SDL_GetPerformanceCounter();
    // Esc and F12 handled from their key events: their presses stay in the input until a tick
    // uses them, so a frame without a tick carries them over; the ticks must not take them then
    // for injected keys and act twice (the menu opened and closed again).
    bool escapeEvent = false, engineMenuKey = false;
    // The render half of a frame: the app's picture, ImGui, presented. The loop calls it every frame;
    // presentNow calls it from inside a long main-thread job (a loading screen's progress). Returns the target size.
    const auto drawFrame = [&](float dt, double realDt) -> glm::ivec2 {
        in.setDrawing(true); // menus read this frame's presses and clicks as they draw (input_impl.h)
        int targetW = cv.width->asInt();
        int targetH = std::max(1, cv.height->asInt());
        const ScreenRect frameArea = sceneArea();
        if (cv.fit->asBool()) { // the frame's shape follows the area it is shown in
            if (frameArea.w > 0 && frameArea.h > 0) targetW = std::max(1, static_cast<int>(std::lround(double(targetH) * frameArea.w / frameArea.h)));
        }
        if (g_frameSizeHook) { // a module sizes the frame itself (setFrameSizeHook)
            const glm::ivec2 size = g_frameSizeHook({targetW, targetH}, {frameArea.w, frameArea.h});
            targetW = std::max(1, size.x), targetH = std::max(1, size.y);
        }
        const int uiScale = cv.uiScale->asInt() > 0 ? cv.uiScale->asInt()
                                                    : std::max(1, static_cast<int>(std::lround(targetH / 400.0)));
        e.renderer->beginFrame(targetW, targetH, uiScale);
        e.renderer->setWireframe(cvars().find("r_wireframe")->asBool());
        e.renderer->setSmoothProbe(cvars().find("r_smooth_probe")->asBool());
        e.renderer->setLightLevels(std::max(lightBands->asInt(), 0));
        e.renderer->setBrightness(brightness->asFloat());
        e.renderer->setContrast(contrast->asFloat());
        FrameContext frame{e.gameTime, dt, *e.renderer, e.alpha};
        {
            DANGINE_ZONE("render");
            app.onRender(frame);
        }
        e.renderer->resetViewport();
        {
            DANGINE_ZONE(render::stage::kWorldDebug); // C1: queued now, drawn into the debug target by endFrame
            debug::flush(*e.renderer, e.renderer->viewProjection()); // debug_draw.h: over the frame, full res
        }

        { // A captured mouse belongs to the game: ImGui gets no pointer (nothing hovers or clicks)
            // and the cursor is held in the scene area, let go at its centre.
            ImGuiIO& io = ImGui::GetIO();
            const ImGuiConfigFlags mouseOff = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;
            const bool captured = inputImpl().mouseCaptured();
            if (captured && !(io.ConfigFlags & ImGuiConfigFlags_NoMouse)) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
            io.ConfigFlags = captured ? io.ConfigFlags | mouseOff : io.ConfigFlags & ~mouseOff;
            int ww = 0, wh = 0, pw = 0, ph = 0;
            SDL_GetWindowSize(e.window, &ww, &wh);
            SDL_GetWindowSizeInPixels(e.window, &pw, &ph);
            const ScreenRect a = sceneArea(); // pixels -> window coordinates
            const float kx = pw > 0 ? static_cast<float>(ww) / pw : 1.0f, ky = ph > 0 ? static_cast<float>(wh) / ph : 1.0f;
            inputImpl().setCaptureArea({static_cast<int>(a.x * kx), static_cast<int>(a.y * ky), static_cast<int>(a.w * kx), static_cast<int>(a.h * ky)});
        }
        applyEngineLook(); // the engine's ImGui look, when its settings changed (fonts only between frames)
        e.renderer->imguiNewFrame();
        ImGui_ImplSDL3_NewFrame();
        inputImpl().feedImGui(); // injected window pointer (MCP)
        ImGui::NewFrame();
        render::imgui_lists::beginFrame(); // guard 4: only C3 and D2 may draw on ImGui's background and foreground lists
        {
            DANGINE_ZONE(render::stage::kDevToolsUi); // C3
            render::ImGuiListsAllowed devTools;
            if (cv.overlay->asBool() && app.devOverlayAllowed()) {
                drawDebugOverlay(e);
            }
            drawEngineMenu(e); // before the app's windows: a menu bar of the app's (the editor studio's) goes below it
        }
        {
            DANGINE_ZONE("ui");
            app.onImGui();
        }
        // C2 screen debug (the labels, AI badges, the frame rate) is the renderer's hook, drawn into the
        // debug target in endFrame (setScreenDebug above): nothing of it on ImGui's lists. The log's HUD
        // output is data (log::hudEntries) the game draws on its own HUD.
        {
            DANGINE_ZONE(render::stage::kDevToolsUi); // C3
            render::ImGuiListsAllowed devTools;
            drawControlIndicator(e); // always visible, even with the overlay hidden
            consoleView().draw(static_cast<float>(realDt));
        }
        render::imgui_lists::check(); // guard 4: nothing else drew over the window with ImGui
        ImGui::Render();
        {
            int ww = 0, wh = 0;
            SDL_GetWindowSizeInPixels(e.window, &ww, &wh);
            const ScreenRect a = sceneArea();
            // The viewport (B) at the scene area's size; none when no viewport is on screen (a tool's page without one).
            const Viewport area = app.viewportShown() ? Viewport{static_cast<int>(a.x), wh - static_cast<int>(a.y + a.h), static_cast<int>(a.w), static_cast<int>(a.h)}
                                                      : Viewport{};
            DANGINE_ZONE("present");
            e.renderer->endFrame(ImGui::GetDrawData(), cv.integerScale->asBool(), area, !app.showsFrame());
            CapturedImage shot;
            if (!windowCaptures.empty() && e.renderer->takeWindowCapture(shot)) {
                for (auto& [args, reply] : windowCaptures) reply(captureResult(e, shot, args, true));
                windowCaptures.clear();
            }
        }
        in.setDrawing(false);
        return {targetW, targetH};
    };
    g_drawFrame = [&] {
        const std::uint64_t t = SDL_GetPerformanceCounter();
        const double realDt = static_cast<double>(t - last) / static_cast<double>(freq);
        SDL_Event event;
        while (SDL_PollEvent(&event)) { // only the window's own: keys wait for the next tick (they are dropped)
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) e.quit = true;
        }
        drawFrame(0.0f, realDt);
        last = t;
    };
    while (!e.quit) {
        // An idle app (nothing moving): sleep until input arrives or the wait runs out. Not while
        // a script runs or the game is stepped (tests and MCP drive those frame by frame).
        if (const float wait = app.idleWaitSeconds(); wait > 0.0f && !scripts.running() && e.stepFrames == 0)
            SDL_WaitEventTimeout(nullptr, static_cast<Sint32>(std::lround(std::min(wait, 1.0f) * 1000.0f)));
        const std::uint64_t now = SDL_GetPerformanceCounter();
        const double realDt = static_cast<double>(now - last) / static_cast<double>(freq);
        last = now;
        prof::beginFrame(e.frameIndex); // the profiler's frame (prof_on)

        const auto escape = [&] {
            if (consoleView().open()) {
                consoleView().close();
            } else if (app.onEscape()) {
                // the game took it (menu)
            } else if (in.mouseCaptured()) {
                in.setMouseCaptured(false); // first Esc frees the mouse
            } else {
                e.quit = true;
            }
        };
        // F12 works even while ImGui has the keyboard.
        const auto toggleEngineMenu = [&] {
            if (!engineMenuAvailable()) return;
            setEngineMenuOpen(!engineMenuOpen());
            if (engineMenuOpen()) in.setMouseCaptured(false); // the cursor, for the menus
        };
        prof::Scope eventsZone("events");
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            in.handleEvent(event);
            if (event.type == SDL_EVENT_QUIT) {
                e.quit = true;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !in.mouseCaptured() &&
                       !ImGui::GetIO().WantCaptureMouse && app.wantsMouseCapture() && !consoleView().open()) {
                in.setMouseCaptured(true); // click into the game to look around
            } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (engineBindingCapture()) {
                    // the key is becoming a binding (F12 > Settings > Bindings; Esc cancels it there)
                } else if (event.key.key == SDLK_GRAVE) {
                    consoleView().toggle();
                    if (consoleView().open()) in.setMouseCaptured(false);
                } else if (event.key.key == SDLK_ESCAPE) {
                    escapeEvent = true;
                    escape();
                } else if (static_cast<Key>(event.key.scancode) == boundKey(Act::EngineMenu)) { // F12 (bindings.h)
                    engineMenuKey = true;
                    toggleEngineMenu();
                } else if (static_cast<Key>(event.key.scancode) == boundKey(Act::Overlay) && app.devOverlayKey()) { // F1
                    cvars().set("dev_overlay", cv.overlay->asBool() ? "0" : "1");
                } else if (event.key.key == SDLK_F11 ||
                           (event.key.key == SDLK_RETURN && (event.key.mod & SDL_KMOD_ALT))) {
                    cvars().set("r_fullscreen", cv.fullscreen->asBool() ? "0" : "1");
                } else if (event.key.key == SDLK_F2) {
                    notifyControlChange(e, static_cast<int>(control::release(e.control, e.realTime,
                                                                             "taken back by user (F2)")));
                }
            }
        }

        in.endEvents(ImGui::GetIO().WantCaptureKeyboard && !in.mouseCaptured());
        { // the free cursor in UI pixels (through the letterboxed blit)
            float mx = 0.0f, my = 0.0f;
            SDL_GetMouseState(&mx, &my);
            const float density = SDL_GetWindowPixelDensity(e.window);
            const int tw = e.renderer->targetWidth(), th = e.renderer->targetHeight();
            const ScreenRect a = sceneArea();
            // As the last frame was shown: the blit may show only part of the frame (setMainSubViewport).
            const BlitPlacement place = placeBlit(tw, th, e.renderer->mainSubViewport().shown, static_cast<int>(a.w),
                                                  static_cast<int>(a.h), cv.integerScale->asBool());
            const Viewport& vp = place.picture;
            const glm::vec4& f = place.frame; // the whole frame (the UI canvas), mapped the same way
            const float px = mx * density - a.x - f.x;
            const float pyTop = my * density - (a.y + a.h - (f.y + f.w));
            g_sceneRect = {a.x + static_cast<float>(vp.x), a.y + a.h - static_cast<float>(vp.y + vp.height),
                           static_cast<float>(vp.width), static_cast<float>(vp.height)};
            const glm::vec2 ui = e.renderer->uiSize();
            glm::vec2 p(px / f.z * ui.x, pyTop / f.w * ui.y);
            if (vp.width <= 0 || f.z <= 0.0f || f.w <= 0.0f || p.x < 0 || p.y < 0 || p.x >= ui.x || p.y >= ui.y) p = glm::vec2(-1.0f);
            in.setPointer(p);
        }

        if (e.mcpRunning) {
            mcpServer.pump(executor); // tool calls run here, between frames
        }
        scripts.update(e); // may pause the game and schedule fixed steps
        notifyControlChange(e, static_cast<int>(control::update(e.control, e.realTime,
                                                                 cv.controlTimeout->asFloat())));
        if (mipmaps->modificationCount != mipMod) {
            mipMod = mipmaps->modificationCount;
            e.renderer->setMipmaps(mipmaps->asBool());
        }
        if (lodBias->modificationCount != lodMod) {
            lodMod = lodBias->modificationCount;
            e.renderer->setLodBias(lodBias->asFloat());
        }
        if (aniso->modificationCount != anisoMod) {
            anisoMod = aniso->modificationCount;
            e.renderer->setAnisotropy(aniso->asFloat());
        }
        if (cv.fullscreen->modificationCount != fullscreenMod) {
            fullscreenMod = cv.fullscreen->modificationCount;
            applyFullscreen();
        }
        if (cv.vsync->modificationCount != vsyncMod) {
            vsyncMod = cv.vsync->modificationCount;
            e.renderer->setVsync(cv.vsync->asBool());
        }

        pumpEngineJobs(); // background-load commits (uploads, spawns) within ld_budget_ms, paused or not

        // Fixed ticks: real time fills the accumulator and each whole kTickSeconds in it is one
        // update. At most kMaxTicks per frame: after a long stall the game slows instead of
        // spiralling. Paused, only engine_step / scripts advance it, one tick per frame.
        constexpr int kMaxTicks = 5;
        int ticks = 0;
        static const CVar* conPause = cvars().find("con_pause");
        if (!e.paused && !(consoleView().open() && conPause->asBool())) {
            double step = realDt;
            if (cv.vsync->asBool()) { // whole display periods: one tick per frame at 60 Hz, no beating
                const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(e.window));
                const double period = (mode && mode->refresh_rate > 0.0f) ? 1.0 / mode->refresh_rate : 0.0;
                step = snapFrameTime(realDt, period, frameResidual);
            }
            e.tickAccumulator += std::min(step, 0.25);
            ticks = static_cast<int>(e.tickAccumulator / kTickSeconds);
            if (ticks > kMaxTicks) ticks = kMaxTicks, e.tickAccumulator = kMaxTicks * kTickSeconds;
            e.tickAccumulator -= ticks * static_cast<double>(kTickSeconds);
            e.alpha = static_cast<float>(std::clamp(e.tickAccumulator / kTickSeconds, 0.0, 1.0));
        } else {
            e.tickAccumulator = 0.0;
            e.alpha = 1.0f;
            if (e.stepFrames > 0) ticks = 1, --e.stepFrames;
        }
        eventsZone.end();
        pollTweaks();     // the tweaks file, when the studio or the game wrote it (tweaks.h)
        pollDataTables(); // readers of an edited table rebuild before the tick (data_tables.h)
        for (int i = 0; i < ticks; ++i) {
            DANGINE_ZONE("tick");
            e.gameTime += kTickSeconds;
            if (!escapeEvent && !engineBindingCapture() && in.pressed(Key::Escape)) escape(); // injected (MCP / scripts): same as the key
            if (!engineMenuKey && !engineBindingCapture() && in.pressed(boundKey(Act::EngineMenu))) toggleEngineMenu(); // likewise
            gatherLocalCommands(in, ++e.tickCount); // the player's bound actions as commands, into its input object (input_commands.h)
            runCommands();
            escapeEvent = engineMenuKey = true; // once per frame
            g_inUpdate = true;
            app.onUpdate(kTickSeconds);
            g_inUpdate = false;
            in.afterUpdate();
            scripts.afterUpdate(e);
            if (const std::optional<std::string> hit = log::takeBreakHit()) { // log break: stop after the tick that wrote it
                e.paused = true;
                e.stepFrames = 0;
                log::write(log::Level::Warn, "log_break", std::format("paused at game time {:.3f} s on: {}", e.gameTime, *hit));
                lastBreak = *hit;
                break;
            }
        }
        if (const std::optional<std::string> hit = log::takeBreakHit()) { // written outside a tick (a load, the UI): pause now
            e.paused = true;
            e.stepFrames = 0;
            log::write(log::Level::Warn, "log_break", std::format("paused at game time {:.3f} s on: {}", e.gameTime, *hit));
            lastBreak = *hit;
        }
        if (ticks == 0 && e.paused) in.discardFrame(); // nothing gathers up while paused
        if (ticks > 0 || e.paused) escapeEvent = engineMenuKey = false; // the presses are used up
        e.ticksLastFrame = ticks;
        g_alpha = e.alpha;
        const float dt = ticks * kTickSeconds;
        syncAudioSettings();                            // snd_backend, the bus volumes
        services().update(static_cast<float>(realDt)); // every service, in real time

        const glm::ivec2 targetSize = drawFrame(dt, realDt);
        const int targetW = targetSize.x, targetH = targetSize.y;

        e.realTime += realDt;
        e.stats.push(static_cast<float>(realDt * 1000.0));
        {
            // Judge only real play: not paused, not scripted, window shown and in front.
            const SDL_WindowFlags wf = SDL_GetWindowFlags(e.window);
            const bool counts = perfMinFps->asFloat() > 0.0f && !e.paused && cmdLine.scriptPath.empty() &&
                                !(wf & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) && (wf & SDL_WINDOW_INPUT_FOCUS) &&
                                app.perfCounts();
            const PerfWatch::Settings ps{.minFps = perfMinFps->asFloat(), .interval = perfInterval->asFloat()};
            perfWatch.frame(e.realTime, static_cast<float>(realDt * 1000.0), counts, ps, [&](const PerfWatch::Window& w) {
                const RenderStats rs = e.renderer->lastFrameStats();
                int ww = 0, wh = 0;
                SDL_GetWindowSizeInPixels(e.window, &ww, &wh);
                const std::string game = app.perfContext();
                const nlohmann::json line = {
                    {"time", localTimestamp()}, {"uptime_s", std::round(e.realTime)},
                    {"fps", std::round(w.fps * 10.0f) / 10.0f}, {"frame_ms_avg", std::round(w.avgMs * 10.0f) / 10.0f},
                    {"frame_ms_max", std::round(w.maxMs)}, {"frames", w.frames}, {"draw_calls", rs.drawCalls},
                    {"triangles", rs.triangles}, {"target", std::format("{}x{}", targetW, targetH)},
                    {"window", std::format("{}x{}", ww, wh)}, {"vsync", cv.vsync->asBool()}, {"game", game}};
                log::warn("low frame rate ({:.1f} fps, worst frame {:.0f} ms) -> perf_reports.jsonl: {}", w.fps, w.maxMs, game);
                std::ofstream("perf_reports.jsonl", std::ios::app) << line.dump() << '\n';
            });
        }
        prof::endFrame();
        ++e.frameIndex;
        for (auto it = pendingExecs.begin(); it != pendingExecs.end();) { // console_exec waiting for frames / a watch
            PendingExec& p = *it;
            ++p.waited;
            std::string held;
            const bool waitedEnough = p.waited >= p.frames;
            const bool holds = p.until.is_null() || evaluateWatchCondition(p.until, held);
            const bool gaveUp = !p.until.is_null() && p.waited >= p.frames + p.maxFrames;
            if (!(waitedEnough && holds) && !gaveUp) {
                ++it;
                continue;
            }
            std::string out = p.out.empty() ? std::string("(ok)\n") : p.out;
            out += std::format("--- after {} frame(s){}\n", p.waited, held.empty() ? "" : ": " + held);
            if (gaveUp && !holds) {
                p.reply(mcp::Protocol::textResult(out + "until did not hold: gave up (max_frames)", true));
            } else {
                if (!p.then.empty()) {
                    log::info("] {}", p.then);
                    const std::string more = console().exec(p.then);
                    out += more.empty() ? "(ok)\n" : more;
                }
                p.reply(mcp::Protocol::textResult(out));
            }
            it = pendingExecs.erase(it);
        }
    }

    g_drawFrame = nullptr;
    log::info("shutting down");
    in.setMouseCaptured(false);
    scripts.abort("engine shutting down");
    mcpServer.stop();
    stopEngineJobs(); // pending jobs may reference game state: drop them before the game shuts down
    app.onShutdown();
    services().stopAll(); // after the game: it may still have used them
    g_frameSizeHook = {}; // it may hold what the app just freed
    log::debug("shutdown: imgui");
    e.renderer->imguiShutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    log::debug("shutdown: renderer");
    e.renderer->shutdown();
    log::debug("shutdown: window");
    SDL_DestroyWindow(e.window);
    log::debug("shutdown: sdl");
    SDL_Quit();
    log::debug("shutdown: done");
    return exitCode;
}

} // namespace dangine
