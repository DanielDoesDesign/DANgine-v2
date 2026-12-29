// The engine's console built-ins, its status section and its watches (engine_commands.h).
#include "core/engine_commands.h"

#include "core/engine_state.h"
#include "devtools/control.h"
#include "devtools/tools.h"
#include "devtools/watch.h"
#include "ui/console_view.h"

#include <dangine/app.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/log.h>

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <vector>

namespace dangine {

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

void registerEngineWatches(EngineState& e) {
    addStatus("engine", [&e] {
        nlohmann::json j{{"fps", std::round(static_cast<double>(e.stats.fps()) * 10.0) / 10.0}, {"frame", e.frameIndex}, {"game_time", std::round(e.gameTime * 100.0) / 100.0},
                         {"paused", e.paused}, {"console_open", consoleView().open()}, {"hidden", hiddenRun()},
                         {"claude_in_control", e.control.controlled}};
        if (const std::string p = log::breakPattern(); !p.empty()) j["log_break"] = {{"pattern", p}, {"hits", log::breakHits()}};
        if (!e.lastBreak.empty()) j["last_break"] = e.lastBreak;
        return j;
    });
    console().addCommand("status", "status [section]: where things stand (engine, scene, log, the game's sections) as JSON; the MCP tool status",
                         [](const Console::Args& a, std::string& out) {
                             const nlohmann::json all = watches::statusSections();
                             if (a.size() > 1 && !all.contains(a[1])) return void(out += std::format("no section {}\n", a[1]));
                             out += (a.size() > 1 ? all[a[1]] : all).dump(1) + "\n";
                         });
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
}

} // namespace dangine
