#include "devtools/tools.h"
#include "devtools/control.h"
#include "core/input_impl.h"
#include "devtools/watch.h"
#include "devtools/ui_items.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/log.h>

#include <SDL3/SDL.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO_DEPRECATION
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
#include <stb_image_write.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>

namespace dangine {

using mcp::json;
using mcp::Protocol;

std::string base64Encode(const std::uint8_t* data, std::size_t size) {
    static constexpr char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((size + 2) / 3 * 4);
    for (std::size_t i = 0; i < size; i += 3) {
        const std::uint32_t b0 = data[i];
        const std::uint32_t b1 = i + 1 < size ? data[i + 1] : 0;
        const std::uint32_t b2 = i + 2 < size ? data[i + 2] : 0;
        const std::uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out += kTable[(triple >> 18) & 63];
        out += kTable[(triple >> 12) & 63];
        out += i + 1 < size ? kTable[(triple >> 6) & 63] : '=';
        out += i + 2 < size ? kTable[triple & 63] : '=';
    }
    return out;
}

namespace {

json schema(json properties = json::object(), json required = json::array()) {
    return json{{"type", "object"}, {"properties", properties}, {"required", required}};
}

json statusJson(const EngineState& e) {
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(e.window, &ww, &wh);
    return json{
        {"fps", std::round(e.stats.fps() * 10.0f) / 10.0f},
        {"frame_ms_avg", std::round(e.stats.average() * 100.0f) / 100.0f},
        {"frame_ms_max", std::round(e.stats.maximum() * 100.0f) / 100.0f},
        {"frame_hitches", std::format("{} of {} frames", e.stats.hitches, e.stats.frames)},
        {"frame_ms_recent", [&] {
             json recent = json::array();
             for (std::size_t i = 0; i < std::min<std::size_t>(e.stats.count, 40); ++i) {
                 const std::size_t k = (e.stats.next + FrameStats::kHistory - 1 - i) % FrameStats::kHistory;
                 recent.push_back(std::round(e.stats.ms[k] * 10.0f) / 10.0f);
             }
             return recent;
         }()},
        {"frame_index", e.frameIndex},
        {"real_time_s", e.realTime},
        {"game_time_s", e.gameTime},
        {"paused", e.paused},
        {"api", e.renderer->apiInfo()},
        {"target_resolution", std::format("{}x{}", e.renderer->targetWidth(), e.renderer->targetHeight())},
        {"window_resolution", std::format("{}x{}", ww, wh)},
        {"control", e.control.controlled ? "claude" : "human"},
        {"draw_calls", e.renderer->lastFrameStats().drawCalls},
        {"triangles", e.renderer->lastFrameStats().triangles},
    };
}

void appendPng(void* context, void* data, int size) {
    auto* buffer = static_cast<std::vector<std::uint8_t>*>(context);
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    buffer->insert(buffer->end(), bytes, bytes + size);
}

json captureFrame(EngineState& e, const json& args) {
    CapturedImage image;
    if (args.value("viewport", false)) { // B: the game's picture alone, at the scene area's size
        if (!e.renderer->captureViewport(image)) return Protocol::textResult("capture failed (no viewport rendered yet?)", true);
        return captureResult(e, image, args, true);
    }
    if (!e.renderer->capture(image)) {
        return Protocol::textResult("capture failed (no frame rendered yet?)", true);
    }
    return captureResult(e, image, args, false);
}

} // namespace

json captureResult(EngineState& e, const CapturedImage& image, const json& args, bool window) {
    const int scale = std::clamp(args.value("scale", window ? 1 : 2), 1, 8);
    const int w = image.width * scale;
    const int h = image.height * scale;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::uint8_t* src = &image.rgba[(static_cast<std::size_t>(y / scale) * image.width + x / scale) * 4];
            std::uint8_t* dst = &pixels[(static_cast<std::size_t>(y) * w + x) * 4];
            std::copy_n(src, 3, dst);
            dst[3] = 255;
        }
    }
    std::vector<std::uint8_t> png;
    stbi_write_png_to_func(appendPng, &png, w, h, 4, pixels.data(), w * 4);

    json content = json::array();
    content.push_back({{"type", "image"}, {"data", base64Encode(png.data(), png.size())}, {"mimeType", "image/png"}});

    std::string info = std::format("{}x{} {}, scaled x{} to {}x{}", image.width, image.height, window ? "window" : "target", scale, w, h);
    if (args.value("save", true)) {
        const char* base = SDL_GetBasePath();
        std::filesystem::path dir = std::filesystem::path(base ? base : "") / "captures";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        auto now = std::chrono::system_clock::now();
        std::filesystem::path file =
            dir / std::format("{}_{:%Y%m%d_%H%M%S}_{}.png", window ? "window" : "frame",
                              std::chrono::floor<std::chrono::seconds>(now), e.frameIndex);
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(png.data()),
                                                    static_cast<std::streamsize>(png.size()));
        info += "\nsaved: " + file.string();
    }
    content.push_back({{"type", "text"}, {"text", info}});
    return json{{"content", content}, {"isError", false}};
}

std::vector<mcp::ToolDef> engineToolDefinitions() {
    std::vector<mcp::ToolDef> defs = {
        {"engine_status", "Live engine stats: fps, frame times, resolution, backend/API, pause state.", schema()},
        {"status",
         "Where things stand, in one call: engine (fps, paused, game time, console, control), scene (running states, "
         "level, entities, player position), log (warning and error counts, the last ones), and the game's own "
         "sections (Squadfare: match, gold). Start here.",
         schema({{"section", {{"type", "string"}, {"description", "only this section"}}}})},
        {"engine_log",
         "Engine log lines, oldest first, each '[seconds] LEVEL [CATEGORY] text', with ' (xN)' when the same line "
         "repeated (folded). The last line gives `next`: pass it as `since` next time to get only newer lines.",
         schema({{"lines", {{"type", "integer"}, {"description", "at most this many, the newest (default 50, 1000 at most)"}}},
                 {"since", {{"type", "integer"}, {"description", "only lines after this cursor (the `next` of an earlier call)"}}},
                 {"level", {{"type", "string"}, {"description", "this level and up: debug, info, warning, error"}}},
                 {"category", {{"type", "string"}, {"description", "only this category (e.g. level, assets, combat; general: untagged)"}}},
                 {"entity", {{"type", "integer"}, {"description", "only lines about this entity ([COMBAT #24])"}}},
                 {"filter", {{"type", "string"}, {"description", "only lines containing this text"}}}})},
        {"console_exec",
         "Run console command(s), ';'-separated, and return the output. 'help' lists commands. "
         "A bare cvar name prints it; 'name value' sets it. To see the effect a frame or more later (UI that "
         "updates as it draws, a state change), give `frames` and/or `until`: the reply waits, then runs `then` "
         "(e.g. the same describe command again) and appends its output. Waiting works paused too (frames are drawn).",
         schema({{"command", {{"type", "string"}}},
                 {"frames", {{"type", "integer"}, {"description", "drawn frames to wait before replying (default 1 when then is given)"}}},
                 {"until", {{"type", "object"}, {"description", "wait until a watch holds, as run_script: {\"watch\": \"pl_ground\", \"eq\": 1} (ops eq ne near lt le gt ge)"}}},
                 {"max_frames", {{"type", "integer"}, {"description", "until: give up after this many frames (default 600): an error with the value read"}}},
                 {"then", {{"type", "string"}, {"description", "command(s) run after the wait; their output is appended"}}}},
                {"command"})},
        {"cvar_get",
         "Get one cvar, or all cvars when name is omitted.",
         schema({{"name", {{"type", "string"}}}})},
        {"cvar_set",
         "Set a cvar, e.g. r_width 160 to change the internal resolution.",
         schema({{"name", {{"type", "string"}}}, {"value", {{"type", "string"}}}}, {"name", "value"})},
        {"engine_pause",
         "Pause or resume game updates (rendering continues).",
         schema({{"paused", {{"type", "boolean"}}}}, {"paused"})},
        {"engine_step",
         "Pause (if needed) and advance exactly N game frames.",
         schema({{"frames", {{"type", "integer"}, {"description", "default 1"}}}})},
        {"control_acquire",
         "Take control explicitly and show the 'CLAUDE IN CONTROL' banner with a reason. Calling it again "
         "while in control replaces the banner text (use it to narrate). State-changing tools also take "
         "control implicitly.",
         schema({{"reason", {{"type", "string"}, {"description", "short text shown in the banner"}}}})},
        {"control_release",
         "Hand control back to the human (banner turns into a 'control released' toast). "
         "Call this when you are done driving the engine.",
         schema()},
        {"input_inject",
         "Hold keys and/or move the mouse as if the player did, from the next game update. Keys use SDL "
         "names (\"W\", \"A\", \"Space\", \"Left Shift\", \"Up\"). The free cursor (menus, editor): "
         "`pointer` [x, y] in UI pixels overrides the real cursor and `buttons` (\"left\", \"right\", "
         "\"middle\") replaces the held set, both for `frames` updates; [] releases. A left press not already "
         "held is a click. `wheel` adds notches (+ = away) to the next update. Drag: {pointer A, buttons "
         "[left], frames big} -> {pointer B, buttons [left]} -> {pointer B, buttons []}. Works hidden and "
         "paused; combine with engine_step for exact timing.",
         schema({{"keys", {{"type", "array"}, {"items", {{"type", "string"}}}, {"description", "key names (SDL), or Mouse 1 / Mouse 2 / Mouse 3 for game mouse buttons"}}},
                 {"frames", {{"type", "integer"}, {"description", "how many game updates to hold (default 30)"}}},
                 {"mouse", {{"type", "array"}, {"items", {{"type", "number"}}},
                            {"description", "[dx, dy] pixels of mouse-look, applied to the next update"}}},
                 {"pointer", {{"type", "array"}, {"items", {{"type", "number"}}},
                              {"description", "[x, y] free cursor in UI pixels (origin top-left)"}}},
                 {"buttons", {{"type", "array"}, {"items", {{"type", "string"}}},
                              {"description", "pointer buttons held: left, right, middle ([] = release)"}}},
                 {"wheel", {{"type", "number"}, {"description", "wheel notches for the next update"}}},
                 {"window", {{"type", "boolean"}, {"description", "pointer/buttons/wheel go to ImGui in window pixels (editor windows); they stay as set until the next call (buttons [] releases)"}}},
                 {"click", {{"type", "string"}, {"description", "click the ImGui widget with this label (exact, else the only one containing it; see ui_items): moves the pointer there, presses and releases"}}},
                 {"in", {{"type", "string"}, {"description", "click: only widgets in a window whose name contains this"}}},
                 {"index", {{"type", "integer"}, {"description", "click: which of several matches (0-based)"}}},
                 {"click_button", {{"type", "string"}, {"description", "click: left (default), right or middle"}}}})},
        {"ui_items",
         "Dear ImGui's windows and widgets last frame, as text: windows (rect [x, y, w, h] in window pixels, "
         "off_screen pixels per side, hidden, collapsed, child_of, dock: node, node_rect, tab_shown, behind, tabs) "
         "and widgets (label, window, rect, visible: the fraction not clipped by its window or the screen, "
         "state: hovered / checked / unchecked / open / closed / input). Filters: `window` (name contains), "
         "`label` (contains), `windows_only`. Click one with input_inject {\"click\": label, \"in\": window}.",
         schema({{"window", {{"type", "string"}}}, {"label", {{"type", "string"}}}, {"windows_only", {{"type", "boolean"}}}})},
        {"capture_frame",
         "Capture the low-res game frame as a PNG (nearest-upscaled), returned inline and saved to disk. "
         "window: true captures the whole window as presented instead (ImGui included, the next frame); "
         "viewport: true the viewport (the game's picture after the upscale, its screen layer, no ImGui) as last rendered.",
         schema({{"window", {{"type", "boolean"}, {"description", "the whole window, UI included (default false)"}}},
                 {"viewport", {{"type", "boolean"}, {"description", "the viewport alone: the game's picture at window resolution (default false)"}}},
                 {"scale", {{"type", "integer"}, {"description", "integer upscale 1-8 (default 2)"}}},
                 {"save", {{"type", "boolean"}, {"description", "also write to bin/captures (default true)"}}}})},
        {"ui_text",
         "Text on screen last frame (game HUD/menus drawn with drawText): position in UI pixels "
         "(origin top-left) and string. Optional `contains` filter. Cheaper than capture_frame.",
         schema({{"contains", {{"type", "string"}}}})},
        {"watch_get",
         "Read live values the game exposes (e.g. pl_x, pl_vy, pl_ground). Omit names for all, with descriptions.",
         schema({{"names", {{"type", "array"}, {"items", {{"type", "string"}}}}}})},
        {"run_script",
         "Run a test scenario in the live engine and return pass/fail, a log and recordings. Pass `steps` "
         "inline or `file` (path to a scenario JSON). Steps (one key each, run in order):\n"
         "  {\"exec\": \"console cmd\"}  {\"tool\": \"player_goto\", \"args\": {...}}\n"
         "  {\"hold\": [\"W\"], \"frames\": 60, \"mouse\": [dx, dy]}   (input for the next N game updates)\n"
         "  {\"step\": 60, \"record\": [\"pl_y\"], \"every\": 5}   (advance N fixed 1/60 s updates)\n"
         "  {\"until\": {\"watch\": \"pl_ground\", \"eq\": 1}, \"max\": 300}   (step until true; fails on max)\n"
         "  {\"expect\": \"pl_z\", \"near\": 2.3, \"tol\": 0.01}   ops: eq near(tol) lt le gt ge\n"
         "  {\"capture\": \"label\"}  {\"note\": \"text\"}\n"
         "  {\"expect_log\": {\"level\": \"warning\", \"none\": true}}   (log lines since the start or the last\n"
         "     {\"log_mark\": true}; also category, filter, entity, min (default 1), max)\n"
         "Values are watches, falling back to cvars. The engine is paused while the script runs and "
         "restored afterwards.",
         schema({{"steps", {{"type", "array"}, {"items", {{"type", "object"}}}}},
                 {"file", {{"type", "string"}}},
                 {"name", {{"type", "string"}}}})},
    };
    for (const ToolSpec& t : gametools::all()) {
        json inputSchema = json::parse(t.inputSchemaJson, nullptr, false);
        if (inputSchema.is_discarded() || !inputSchema.is_object()) {
            log::error("game tool '{}' has an invalid input schema; using an empty one", t.name);
            inputSchema = schema();
        }
        defs.push_back({t.name, t.description, inputSchema});
    }
    return defs;
}

void notifyControlChange(EngineState& e, int changeValue) {
    const auto change = static_cast<control::Change>(changeValue);
    if (change == control::Change::None) {
        return;
    }
    if (change == control::Change::Acquired) {
        log::info("CONTROL: Claude took control ({})", e.control.reason);
        SDL_SetWindowTitle(e.window, (e.baseTitle + "  [CLAUDE IN CONTROL]").c_str());
    } else {
        log::info("CONTROL: released - {}", e.control.releaseReason);
        SDL_SetWindowTitle(e.window, e.baseTitle.c_str());
    }
}

void applyToolControl(EngineState& e, const std::string& name, const json& args) {
    const ToolSpec* game = gametools::find(name);
    const bool changesState = game ? game->changesState : control::isMutatingTool(name);
    if (name == "control_release" || !changesState) {
        control::observe(e.control, e.realTime);
        return;
    }
    std::string reason = name == "control_acquire" ? args.value("reason", "driving the engine")
                       : name == "console_exec"    ? "console: " + args.value("command", "")
                       : name == "cvar_set"        ? "set " + args.value("name", "")
                       : name == "run_script"      ? "script " + args.value("name", args.value("file", "(inline)"))
                                                   : name;
    const auto change = control::acquire(e.control, e.realTime, reason);
    if (change == control::Change::None && name == "control_acquire") {
        e.control.reason = reason; // re-acquiring updates the banner text (narration)
    }
    notifyControlChange(e, static_cast<int>(change));
}

json executeEngineTool(EngineState& e, const std::string& name, const json& args) {
    applyToolControl(e, name, args);
    return runEngineTool(e, name, args);
}

json runEngineTool(EngineState& e, const std::string& name, const json& args) {
    if (const ToolSpec* game = gametools::find(name)) {
        ToolReply reply = game->handler(args.dump());
        return Protocol::textResult(reply.text, reply.isError);
    }
    if (name == "ui_text") {
        const std::string filter = args.value("contains", "");
        json items = json::array();
        const std::vector<UITextItem> texts = e.renderer->lastFrameText();
        for (std::size_t i = 0; i < texts.size(); ++i) {
            const UITextItem& t = texts[i];
            // Skip drop shadows: the same string drawn again right after, offset by (-1, -1).
            if (i + 1 < texts.size() && texts[i + 1].text == t.text && texts[i + 1].x == t.x - 1.0f &&
                texts[i + 1].y == t.y - 1.0f) {
                continue;
            }
            if (filter.empty() || t.text.find(filter) != std::string::npos) {
                json item = {{"x", t.x}, {"y", t.y}, {"text", t.text}};
                if (t.screen) item["layer"] = "screen"; // UILayer::Screen: x, y in the screen canvas's pixels
                items.push_back(std::move(item));
            }
        }
        return Protocol::textResult(
            json{{"ui_size", {e.renderer->uiSize().x, e.renderer->uiSize().y}}, {"items", items}}.dump(2));
    }
    if (name == "ui_items") {
        const json snap = uiitems::snapshot(args.value("window", ""), args.value("label", ""), args.value("windows_only", false));
        // One window / widget a line: compact, and easy to scan.
        const auto list = [](const json& a) {
            std::string s;
            for (std::size_t i = 0; i < a.size(); ++i) s += (i ? ",\n  " : "\n  ") + a[i].dump();
            return s + "\n]";
        };
        std::string text = "{\"screen\": " + snap["screen"].dump() + ",\n\"windows\": [" + list(snap["windows"]);
        if (snap.contains("items")) text += ",\n\"items\": [" + list(snap["items"]);
        return Protocol::textResult(text + "}");
    }
    if (name == "watch_get") {
        json out = json::object();
        if (args.contains("names") && args["names"].is_array() && !args["names"].empty()) {
            for (const auto& n : args["names"]) {
                const std::string key = n.get<std::string>();
                auto v = watches::read(key);
                out[key] = v ? json(*v) : json(nullptr);
            }
        } else {
            for (const auto& [n, desc, value] : watches::list()) {
                out[n] = {{"value", value}, {"description", desc}};
            }
        }
        return Protocol::textResult(out.dump(2));
    }
    if (name == "run_script") {
        return Protocol::textResult("run_script cannot be nested inside a script", true);
    }
    if (name == "control_release") {
        control::observe(e.control, e.realTime);
        const auto change = control::release(e.control, e.realTime, "released by Claude");
        notifyControlChange(e, static_cast<int>(change));
        return Protocol::textResult(change == control::Change::Released ? "control released"
                                                                         : "was not in control");
    }
    if (name == "control_acquire") {
        return Protocol::textResult("control held: " + e.control.reason);
    }
    if (name == "engine_status") {
        json s = statusJson(e);
        s["mcp_port"] = e.mcpPort;
        return Protocol::textResult(s.dump(2));
    }
    if (name == "status") {
        const nlohmann::json all = watches::statusSections();
        const std::string section = args.value("section", "");
        if (section.empty()) return Protocol::textResult(all.dump(1));
        if (!all.contains(section)) return Protocol::textResult("no section " + section + "; sections: " + [&] {
                std::string names;
                for (const auto& [k, v] : all.items()) names += (names.empty() ? "" : ", ") + k;
                return names;
            }(), true);
        return Protocol::textResult(all[section].dump(1));
    }
    if (name == "engine_log") {
        const std::size_t lines = static_cast<std::size_t>(std::clamp(args.value("lines", 50), 1, 1000));
        const std::uint64_t since = args.value("since", std::uint64_t{0});
        log::Level min = log::Level::Debug;
        if (args.contains("level") && !log::parseLevel(args.value("level", ""), min))
            return Protocol::textResult("level: debug, info, warning or error", true);
        const std::string category = args.value("category", ""), filter = args.value("filter", "");
        const std::uint64_t entity = args.value("entity", std::uint64_t{0});
        const std::uint64_t next = log::lastSeq();
        std::vector<std::string> picked;
        const std::vector<log::Entry> all = log::entries(since, 4000);
        for (auto it = all.rbegin(); it != all.rend() && picked.size() < lines; ++it) {
            if (it->level < min || (!category.empty() && it->category != category) || (entity && it->entity != entity)) continue;
            std::string line = log::format(*it);
            if (!filter.empty() && line.find(filter) == std::string::npos) continue;
            picked.push_back(std::move(line));
        }
        std::string out;
        for (auto it = picked.rbegin(); it != picked.rend(); ++it) out += *it + '\n';
        if (picked.empty()) out += "(no matching lines)\n";
        out += std::format("next: {}", next);
        return Protocol::textResult(out);
    }
    if (name == "console_exec") {
        const std::string command = args.value("command", "");
        log::info("] {}", command);
        std::string out = console().exec(command);
        return Protocol::textResult(out.empty() ? "(ok)" : out);
    }
    if (name == "cvar_get") {
        auto describe = [](const CVar& v) {
            return json{{"name", v.name}, {"value", v.value}, {"default", v.defaultValue},
                        {"description", v.description}, {"latched", (v.flags & CVAR_LATCHED) != 0},
                        {"readonly", (v.flags & CVAR_READONLY) != 0}};
        };
        if (args.contains("name")) {
            const CVar* v = cvars().find(args["name"].get<std::string>());
            return v ? Protocol::textResult(describe(*v).dump(2))
                     : Protocol::textResult("unknown cvar", true);
        }
        json all = json::array();
        for (const CVar* v : cvars().list()) all.push_back(describe(*v));
        return Protocol::textResult(all.dump(2));
    }
    if (name == "cvar_set") {
        const std::string var = args.value("name", "");
        const std::string value = args.contains("value") && !args["value"].is_string() ? args["value"].dump()
                                                                                      : args.value("value", "");
        switch (cvars().set(var, value)) {
        case CVarRegistry::SetResult::Unknown: return Protocol::textResult("unknown cvar: " + var, true);
        case CVarRegistry::SetResult::ReadOnly: return Protocol::textResult(var + " is read-only", true);
        case CVarRegistry::SetResult::Ok: break;
        }
        const CVar* v = cvars().find(var);
        log::info("cvar {} = \"{}\" (via MCP)", var, v->value);
        return Protocol::textResult(std::format("{} = \"{}\"{}", var, v->value,
                                                (v->flags & CVAR_LATCHED) ? " (takes effect on restart)" : ""));
    }
    if (name == "engine_pause") {
        e.paused = args.value("paused", true);
        e.stepFrames = 0;
        return Protocol::textResult(e.paused ? "paused" : "running");
    }
    if (name == "engine_step") {
        e.paused = true;
        e.stepFrames += std::clamp(args.value("frames", 1), 1, 10000);
        return Protocol::textResult(std::format("stepping {} frame(s) from game time {:.3f}s", e.stepFrames,
                                                e.gameTime));
    }
    if (name == "input_inject" && args.contains("click")) { // an ImGui widget, by its label
        std::string why;
        const std::optional<ImVec2> at = uiitems::find(args.value("click", ""), args.value("in", ""), args.value("index", -1), why);
        if (!at) return Protocol::textResult(why, true);
        const std::string b = args.value("click_button", "left");
        inputImpl().injectWindowClick({at->x, at->y}, b == "right" ? 1 : b == "middle" ? 2 : 0);
        return Protocol::textResult(std::format("clicking '{}' at ({:.0f}, {:.0f}) (pressed and released over the next frames)", args.value("click", ""), at->x, at->y));
    }
    if (name == "input_inject") {
        std::vector<std::string> keys = args.value("keys", std::vector<std::string>{});
        const int frames = std::clamp(args.value("frames", 30), 1, 100000);
        glm::vec2 mouse(0.0f);
        if (args.contains("mouse") && args["mouse"].size() == 2) {
            mouse = {args["mouse"][0].get<float>(), args["mouse"][1].get<float>()};
        }
        std::optional<glm::vec2> pointer;
        if (args.contains("pointer")) {
            if (!args["pointer"].is_array() || args["pointer"].size() != 2)
                return Protocol::textResult("pointer must be [x, y]", true);
            pointer = glm::vec2(args["pointer"][0].get<float>(), args["pointer"][1].get<float>());
        }
        std::optional<unsigned> buttons;
        if (args.contains("buttons")) {
            buttons = 0u;
            for (const auto& b : args["buttons"]) {
                const std::string n = b.get<std::string>();
                if (n == "left") *buttons |= 1u;
                else if (n == "right") *buttons |= 2u;
                else if (n == "middle") *buttons |= 4u;
                else return Protocol::textResult("unknown button: " + n + " (left, right, middle)", true);
            }
        }
        std::vector<std::string> unknown = inputImpl().inject(keys, frames, mouse);
        if (!unknown.empty()) {
            std::string list;
            for (const auto& k : unknown) list += (list.empty() ? "" : ", ") + k;
            return Protocol::textResult("unknown key name(s): " + list, true);
        }
        if (args.value("window", false)) inputImpl().injectWindowPointer(pointer, buttons, args.value("wheel", 0.0f));
        else inputImpl().injectPointer(pointer, buttons, args.value("wheel", 0.0f), frames);
        std::string text = std::format("holding {} key(s) for the next {} game update(s)", keys.size(), frames);
        if (pointer) text += std::format("; pointer ({:.1f}, {:.1f})", pointer->x, pointer->y);
        if (buttons) text += std::format("; buttons {}{}{}", *buttons & 1u ? "L" : "-", *buttons & 2u ? "R" : "-",
                                         *buttons & 4u ? "M" : "-");
        return Protocol::textResult(text);
    }
    if (name == "capture_frame") {
        return captureFrame(e, args);
    }
    return Protocol::textResult("unknown tool: " + name, true);
}

} // namespace dangine
