// The editor's frame-time graph (frame_graph.h).
#include <dangine/editor/frame_graph.h>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <unordered_map>

namespace dangine {

namespace {

constexpr std::size_t kHistory = 240; // about 4 s at 60 fps

struct History {
    std::array<float, kHistory> ms{};
    std::size_t next = 0, count = 0;
    int frame = -1; // the ImGui frame last recorded (one sample a frame, however often it is drawn)
};

} // namespace

FrameGraphStats frameGraph(const char* id, ImVec2 size, float ceilingMs) {
    static std::unordered_map<std::string, History> histories;
    History& h = histories[id];
    if (const int frame = ImGui::GetFrameCount(); frame != h.frame) {
        h.frame = frame;
        h.ms[h.next] = ImGui::GetIO().DeltaTime * 1000.0f;
        h.next = (h.next + 1) % kHistory;
        h.count = std::min(h.count + 1, kHistory);
    }
    std::array<float, kHistory> ordered{}; // oldest first
    const std::size_t start = (h.next + kHistory - h.count) % kHistory;
    FrameGraphStats out;
    float sum = 0.0f;
    for (std::size_t i = 0; i < h.count; ++i) {
        ordered[i] = h.ms[(start + i) % kHistory];
        sum += ordered[i];
        out.maximumMs = std::max(out.maximumMs, ordered[i]);
    }
    out.averageMs = h.count ? sum / static_cast<float>(h.count) : 0.0f;
    out.fps = out.averageMs > 0.0f ? 1000.0f / out.averageMs : 0.0f;
    ImGui::Text("FPS %.1f   frame %.2f ms (max %.2f)", out.fps, out.averageMs, out.maximumMs);
    if (size.x <= 0.0f) size.x = ImGui::GetContentRegionAvail().x;
    ImGui::PlotLines(std::format("##{}", id).c_str(), ordered.data(), static_cast<int>(h.count), 0, "frame ms", 0.0f, ceilingMs, size);
    return out;
}

} // namespace dangine
