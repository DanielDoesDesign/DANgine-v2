// The running engine (engine_loop.h): start, between frames, the ticks, after the frame, shutdown.
#include "core/engine_loop.h"

#include "audio/audio_backends.h"
#include "core/engine_commands.h"
#include "core/frame_timing.h"
#include "core/input_impl.h"
#include "core/jobs_internal.h"
#include "devtools/control.h"
#include "devtools/tools.h"
#include "devtools/ui_items.h"
#include "render/debug_target.h"
#include "ui/console_view.h"
#include "ui/engine_menu_view.h"
#include "ui/fps_counter.h"
#include "ui/relative_windows.h"

#include <dangine/audio.h>
#include <dangine/bindings.h>
#include <dangine/console.h>
#include <dangine/data_tables.h>
#include <dangine/debug_draw.h>
#include <dangine/engine_menu.h>
#include <dangine/files.h>
#include <dangine/imgui_look.h>
#include <dangine/input_commands.h>
#include <dangine/log.h>
#include <dangine/reflect.h>
#include <dangine/render/stages.h>
#include <dangine/services.h>
#include <dangine/sound.h>
#include <dangine/tweaks.h>

#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED // the game owns main(); we only need SDL_SetMainReady
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdio>
#include <format>
#include <fstream>
#include <string>

namespace dangine {

// The engine's registrations come first (cvars, commands, watches), then the command line, which may
// set any of them; a game's cvars on it wait for the game (setDeferredCvars in start).
Engine::Engine(App& app, const AppConfig& config, int argc, char** argv)
    : app_(app), config_(config), cv_(registerEngineCVars()), in_(inputImpl()), mcp_(e_, scripts_), vsyncChange_(cv_.vsync),
      fullscreenChange_(cv_.fullscreen), anisoChange_(cv_.aniso), lodChange_(cv_.lodBias), mipChange_(cv_.mipmaps) {
    e_.app = &app;
    e_.baseTitle = config.title;
    registerServiceCommands(); // the service locator (services.h), first: everything after may use it
    registerAudio();           // the audio service's backends, cvars and commands (audio.h)
    registerSoundEvents();     // sound events, emitters and music players (sound.h)
    registerEngineCommands(e_);
    log::registerLogCommands(); // log ..., the HUD log's cvars (log.h)
    registerHitchWatches(e_);
    prof::registerProfiler(); // prof_on, the profile tool
    debug::registerDebugDraw();
    render::registerStageCommands(); // r_stages (render/stages.h)
    registerEngineWatches(e_);

    cmdLine_ = parseCommandLine(argc, argv);
    loopShared().hiddenRun = cmdLine_.hidden;
    // Tests make no sound: hidden and scripted runs play on the simulated backend unless told otherwise.
    if ((cmdLine_.hidden || cmdLine_.scripted()) && !cmdLine_.names("snd_backend")) cvars().set("snd_backend", AudioService::kDefaultBackend);
    cvars().add("script_active", cmdLine_.scripted() ? "1" : "0", "1 when started with --script (games skip their title menu)", CVAR_READONLY);
}

bool Engine::start() {
    log::info("DANgine 0.1.0 starting ({})", config_.title);
    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMEPAD)) {
        log::error("SDL_Init failed: {}", SDL_GetError());
        return false;
    }
    log::info("SDL {}.{}.{}", SDL_VERSIONNUM_MAJOR(SDL_GetVersion()), SDL_VERSIONNUM_MINOR(SDL_GetVersion()), SDL_VERSIONNUM_MICRO(SDL_GetVersion()));

    // The window and the renderer.
    e_.renderer = createGLRenderer();
    const SDL_WindowFlags shown = (cmdLine_.hidden ? SDL_WINDOW_HIDDEN : 0) | (config_.maximized && !cmdLine_.hidden ? SDL_WINDOW_MAXIMIZED : 0);
    e_.window = SDL_CreateWindow(config_.title.c_str(), config_.windowWidth, config_.windowHeight,
                                 SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | shown);
    if (!e_.window) {
        log::error("SDL_CreateWindow failed: {}", SDL_GetError());
        SDL_Quit();
        return false;
    }
    if (!e_.renderer->init(e_.window)) {
        log::error("renderer failed to initialise (OpenGL 4.6 core required)");
        e_.renderer->shutdown();
        SDL_DestroyWindow(e_.window);
        SDL_Quit();
        return false;
    }
    e_.renderer->setVsync(cv_.vsync->asBool());
    DebugTarget::setScreenHook(*e_.renderer, [this](const ScreenDebugFrame& f) { // C2 screen debug, into the debug target
        debug::drawScreen(f.canvas, f.frame, f.textScale);                       // the labels and AI badges
        if (cv_.showFps->asBool()) drawFpsCounter(e_, f.canvas, f.size, f.textScale);
    });
    e_.renderer->setAnisotropy(cv_.aniso->asFloat());
    e_.renderer->setLodBias(cv_.lodBias->asFloat());
    e_.renderer->setMipmaps(cv_.mipmaps->asBool());
    anisoChange_ = CVarChange(cv_.aniso), lodChange_ = CVarChange(cv_.lodBias), mipChange_ = CVarChange(cv_.mipmaps);
    in_.attach(e_.window);
    vsyncChange_ = CVarChange(cv_.vsync);
    if (cv_.fullscreen->asBool() && !SDL_SetWindowFullscreen(e_.window, true)) log::warn("fullscreen change failed: {}", SDL_GetError());
    fullscreenChange_ = CVarChange(cv_.fullscreen);

    // ImGui: the dev tools and the editor.
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    uiitems::install(); // every widget, each frame, for the MCP tools (ui_items, click by label)
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable; // tool windows (the level editor) dock
    static std::string layoutFile; // ImGui keeps the pointer
    if (!config_.imguiLayoutFile.empty() && !cmdLine_.hidden) layoutFile = executableDir() + "/" + config_.imguiLayoutFile;
    ImGui::GetIO().IniFilename = layoutFile.empty() ? nullptr : layoutFile.c_str();
    relwin::install(); // floating windows kept as fractions of the game window (relative_windows.h)
    if (!e_.renderer->imguiInit()) {
        log::error("ImGui backend init failed");
        return false;
    }

    // The app, after what it may use.
    startEngineJobs();        // before onInit: games may submit jobs there
    registerCoreReflection(); // the engine's components for the inspector and the tweaks (reflect.h)
    registerEngineMenu(e_);   // before onInit: the engine's items come first, the app adds its own
    registerEngineLook();     // dev_theme / dev_font / dev_font_size, kept with the engine settings (imgui_look.h)
    setEngineMenuOpen(config_.engineMenuOpen);
    if (!app_.onInit(*e_.renderer)) {
        log::error("App::onInit failed");
        e_.quit = true;
    }
    if (!cmdLine_.scripted()) loadEngineSettings(cmdLine_.named); // the saved engine settings; scripted runs start clean
    // The console's greeting, saved history and autoexec.cfg (LimboConsole's); tests and scripts
    // (hidden or scripted runs) neither read nor write them.
    consoleView().start(config_.title, !cmdLine_.hidden && !cmdLine_.scripted());
    setDeferredCvars(cmdLine_); // the game's cvars exist now

    // The dev tools that drive it: MCP, a --script.
    if (cv_.mcpEnable->asBool()) mcp_.start(cv_.mcpPort->asInt());
    if (cmdLine_.scripted()) {
        std::string error;
        const bool exitAfter = cmdLine_.scriptExit;
        const auto onDone = [this, exitAfter](const mcp::json& result) {
            std::printf("%s\n", result.dump(2).c_str());
            exitCode_ = result.value("passed", false) ? 0 : 1;
            if (exitAfter) e_.quit = true;
        };
        if (!scripts_.start(e_, {{"file", cmdLine_.scriptPath}}, onDone, error)) {
            log::error("--script: {}", error);
            exitCode_ = 2;
            if (exitAfter) e_.quit = true;
        }
    }

    freq_ = SDL_GetPerformanceFrequency();
    last_ = SDL_GetPerformanceCounter();
    loopShared().running = this;
    return true;
}

// An idle app (nothing moving): sleep until input arrives or the wait runs out. Not while a script runs
// or the game is stepped (tests and MCP drive those frame by frame).
void Engine::waitWhileIdle() {
    const float wait = app_.idleWaitSeconds();
    if (wait > 0.0f && !scripts_.running() && e_.stepFrames == 0)
        SDL_WaitEventTimeout(nullptr, static_cast<Sint32>(std::lround(std::min(wait, 1.0f) * 1000.0f)));
}

void Engine::betweenFrames() {
    mcp_.pump();           // tool calls run here, between frames
    scripts_.update(e_);   // may pause the game and schedule fixed steps
    notifyControlChange(e_, static_cast<int>(control::update(e_.control, e_.realTime, cv_.controlTimeout->asFloat())));
    applyChangedSettings();
    pumpEngineJobs(); // background-load commits (uploads, spawns) within ld_budget_ms, paused or not
}

void Engine::applyChangedSettings() {
    if (mipChange_.changed()) e_.renderer->setMipmaps(cv_.mipmaps->asBool());
    if (lodChange_.changed()) e_.renderer->setLodBias(cv_.lodBias->asFloat());
    if (anisoChange_.changed()) e_.renderer->setAnisotropy(cv_.aniso->asFloat());
    if (fullscreenChange_.changed() && !SDL_SetWindowFullscreen(e_.window, cv_.fullscreen->asBool()))
        log::warn("fullscreen change failed: {}", SDL_GetError());
    if (vsyncChange_.changed()) e_.renderer->setVsync(cv_.vsync->asBool());
}

// Fixed ticks (frame_timing.h): as many 1/60 s game updates as the real time asks for, at most five.
// Paused (or the console open with con_pause), only engine_step and scripts advance it, a tick a frame.
void Engine::runTicks() {
    constexpr int kMaxTicks = 5;
    ticks_ = 0;
    if (!e_.paused && !(consoleView().open() && cv_.conPause->asBool())) {
        double step = realDt_;
        if (cv_.vsync->asBool()) { // whole display periods: one tick per frame at 60 Hz, no beating
            const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(e_.window));
            const double period = (mode && mode->refresh_rate > 0.0f) ? 1.0 / mode->refresh_rate : 0.0;
            step = snapFrameTime(realDt_, period, frameResidual_);
        }
        const FixedTicks t = advanceTicks(e_.tickAccumulator, step, kTickSeconds, kMaxTicks);
        ticks_ = t.ticks, e_.tickAccumulator = t.accumulator, e_.alpha = t.alpha;
    } else {
        e_.tickAccumulator = 0.0;
        e_.alpha = 1.0f;
        if (e_.stepFrames > 0) ticks_ = 1, --e_.stepFrames;
    }
    eventsZone_.reset(); // (opened by handleEvents)
    pollTweaks();     // the tweaks file, when the studio or the game wrote it (tweaks.h)
    pollDataTables(); // readers of an edited table rebuild before the tick (data_tables.h)

    for (int i = 0; i < ticks_; ++i) {
        DANGINE_ZONE("tick");
        e_.gameTime += kTickSeconds;
        // Injected Esc and F12 (MCP, scripts): the same as the keys, unless their key event already acted.
        if (!escapeEvent_ && !engineBindingCapture() && in_.pressed(Key::Escape)) escape();
        if (!engineMenuKey_ && !engineBindingCapture() && in_.pressed(boundKey(Act::EngineMenu))) toggleEngineMenu();
        gatherLocalCommands(in_, ++e_.tickCount); // the player's bound actions as commands, into its input object (input_commands.h)
        runCommands();
        escapeEvent_ = engineMenuKey_ = true; // once per frame
        loopShared().inUpdate = true;
        app_.onUpdate(kTickSeconds);
        loopShared().inUpdate = false;
        in_.afterUpdate();
        scripts_.afterUpdate(e_);
        if (takeLogBreak()) break; // stop after the tick that wrote it
    }
    takeLogBreak(); // written outside a tick (a load, the UI): pause now
    if (ticks_ == 0 && e_.paused) in_.discardFrame(); // nothing gathers up while paused
    if (ticks_ > 0 || e_.paused) escapeEvent_ = engineMenuKey_ = false; // the presses are used up
    e_.ticksLastFrame = ticks_;
    loopShared().alpha = e_.alpha;
    syncAudioSettings();                             // snd_backend, the bus volumes
    services().update(static_cast<float>(realDt_)); // every service, in real time
}

// A log break (log_break: a pattern the log watches for) hit: the game pauses there.
bool Engine::takeLogBreak() {
    const std::optional<std::string> hit = log::takeBreakHit();
    if (!hit) return false;
    e_.paused = true;
    e_.stepFrames = 0;
    log::write(log::Level::Warn, "log_break", std::format("paused at game time {:.3f} s on: {}", e_.gameTime, *hit));
    e_.lastBreak = *hit;
    return true;
}

void Engine::drawFrame() { drawFrame(ticks_ * kTickSeconds, realDt_); }

void Engine::afterFrame() {
    e_.realTime += realDt_;
    e_.stats.push(static_cast<float>(realDt_ * 1000.0));
    reportLowFrameRate();
    prof::endFrame();
    ++e_.frameIndex;
    mcp_.afterFrame(); // console_exec waiting for frames / a watch
}

// A second of real play under perf_min_fps: a warning, and a line in perf_reports.jsonl. Only real
// play counts: not paused, not scripted, the window shown and in front, and the app agrees.
void Engine::reportLowFrameRate() {
    const SDL_WindowFlags wf = SDL_GetWindowFlags(e_.window);
    const bool counts = cv_.perfMinFps->asFloat() > 0.0f && !e_.paused && !cmdLine_.scripted() &&
                        !(wf & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) && (wf & SDL_WINDOW_INPUT_FOCUS) && app_.perfCounts();
    const PerfWatch::Settings settings{.minFps = cv_.perfMinFps->asFloat(), .interval = cv_.perfInterval->asFloat()};
    perfWatch_.frame(e_.realTime, static_cast<float>(realDt_ * 1000.0), counts, settings, [&](const PerfWatch::Window& w) {
        const RenderStats rs = e_.renderer->lastFrameStats();
        int ww = 0, wh = 0;
        SDL_GetWindowSizeInPixels(e_.window, &ww, &wh);
        const std::string game = app_.perfContext();
        const nlohmann::json line = {
            {"time", localTimestamp()}, {"uptime_s", std::round(e_.realTime)},
            {"fps", std::round(w.fps * 10.0f) / 10.0f}, {"frame_ms_avg", std::round(w.avgMs * 10.0f) / 10.0f},
            {"frame_ms_max", std::round(w.maxMs)}, {"frames", w.frames}, {"draw_calls", rs.drawCalls},
            {"triangles", rs.triangles}, {"target", std::format("{}x{}", targetSize_.x, targetSize_.y)},
            {"window", std::format("{}x{}", ww, wh)}, {"vsync", cv_.vsync->asBool()}, {"game", game}};
        log::warn("low frame rate ({:.1f} fps, worst frame {:.0f} ms) -> perf_reports.jsonl: {}", w.fps, w.maxMs, game);
        std::ofstream("perf_reports.jsonl", std::ios::app) << line.dump() << '\n';
    });
}

int Engine::shutdown() {
    loopShared().running = nullptr;
    log::info("shutting down");
    in_.setMouseCaptured(false);
    scripts_.abort("engine shutting down");
    mcp_.stop();
    stopEngineJobs(); // pending jobs may reference game state: drop them before the game shuts down
    app_.onShutdown();
    services().stopAll();             // after the game: it may still have used them
    loopShared().frameSizeHook = {}; // it may hold what the app just freed
    log::debug("shutdown: imgui");
    e_.renderer->imguiShutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    log::debug("shutdown: renderer");
    e_.renderer->shutdown();
    log::debug("shutdown: window");
    SDL_DestroyWindow(e_.window);
    log::debug("shutdown: sdl");
    SDL_Quit();
    log::debug("shutdown: done");
    return exitCode_;
}

} // namespace dangine
