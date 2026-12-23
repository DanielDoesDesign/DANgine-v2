#include "devtools/tools.h"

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
        {"frame_index", e.frameIndex},
        {"real_time_s", e.realTime},
        {"game_time_s", e.gameTime},
        {"paused", e.paused},
        {"backend", e.renderer->backendName()},
        {"api", e.renderer->apiInfo()},
        {"target_resolution", std::format("{}x{}", e.renderer->targetWidth(), e.renderer->targetHeight())},
        {"window_resolution", std::format("{}x{}", ww, wh)},
    };
}

void appendPng(void* context, void* data, int size) {
    auto* buffer = static_cast<std::vector<std::uint8_t>*>(context);
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    buffer->insert(buffer->end(), bytes, bytes + size);
}

json captureFrame(EngineState& e, const json& args) {
    CapturedImage image;
    if (!e.renderer->capture(image)) {
        return Protocol::textResult("capture failed (no frame rendered yet?)", true);
    }
    const int scale = std::clamp(args.value("scale", 2), 1, 8);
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

    std::string info = std::format("{}x{} target, scaled x{} to {}x{}", image.width, image.height, scale, w, h);
    if (args.value("save", true)) {
        const char* base = SDL_GetBasePath();
        std::filesystem::path dir = std::filesystem::path(base ? base : "") / "captures";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        auto now = std::chrono::system_clock::now();
        std::filesystem::path file =
            dir / std::format("frame_{:%Y%m%d_%H%M%S}_{}.png",
                              std::chrono::floor<std::chrono::seconds>(now), e.frameIndex);
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(png.data()),
                                                    static_cast<std::streamsize>(png.size()));
        info += "\nsaved: " + file.string();
    }
    content.push_back({{"type", "text"}, {"text", info}});
    return json{{"content", content}, {"isError", false}};
}

} // namespace

std::vector<mcp::ToolDef> engineToolDefinitions() {
    return {
        {"engine_status", "Live engine stats: fps, frame times, resolution, backend/API, pause state.", schema()},
        {"engine_log",
         "Recent engine log lines (oldest first).",
         schema({{"lines", {{"type", "integer"}, {"description", "how many lines (default 50)"}}},
                 {"filter", {{"type", "string"}, {"description", "only lines containing this text"}}}})},
        {"console_exec",
         "Run console command(s), ';'-separated, and return the output. 'help' lists commands. "
         "A bare cvar name prints it; 'name value' sets it.",
         schema({{"command", {{"type", "string"}}}}, {"command"})},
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
        {"capture_frame",
         "Capture the low-res game frame as a PNG (nearest-upscaled), returned inline and saved to disk.",
         schema({{"scale", {{"type", "integer"}, {"description", "integer upscale 1-8 (default 2)"}}},
                 {"save", {{"type", "boolean"}, {"description", "also write to bin/captures (default true)"}}}})},
    };
}

json executeEngineTool(EngineState& e, const std::string& name, const json& args) {
    if (name == "engine_status") {
        json s = statusJson(e);
        s["mcp_port"] = e.mcpPort;
        return Protocol::textResult(s.dump(2));
    }
    if (name == "engine_log") {
        const int lines = std::clamp(args.value("lines", 50), 1, 1000);
        std::string out;
        for (const std::string& line : log::tail(static_cast<std::size_t>(lines), args.value("filter", ""))) {
            out += line + '\n';
        }
        return Protocol::textResult(out.empty() ? "(no matching lines)" : out);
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
    if (name == "capture_frame") {
        return captureFrame(e, args);
    }
    return Protocol::textResult("unknown tool: " + name, true);
}

} // namespace dangine
