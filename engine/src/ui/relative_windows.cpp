#include "relative_windows.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <cstdio>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace dangine::relwin {

namespace {

struct Entry {
    std::string name;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    bool valid = false;
};

std::unordered_map<ImGuiID, Entry> g_saved; // by window id (ImHashStr of its name)
std::unordered_set<ImGuiID> g_placed;       // windows already given their saved fractions this run
ImVec2 g_lastSize(0.0f, 0.0f);              // the game window's size last frame

bool tracked(const ImGuiWindow* w) {
    constexpr ImGuiWindowFlags kSkip = ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_Popup |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
    return !(w->Flags & kSkip) && w->DockId == 0 && !w->DockNodeAsHost;
}

void place(ImGuiWindow* w, const ImGuiViewport* vp, float x, float y, float fw, float fh) {
    const ImVec2 size(fw * vp->Size.x, fh * vp->Size.y);
    if (!(w->Flags & ImGuiWindowFlags_AlwaysAutoResize) && size.x > 1.0f && size.y > 1.0f) ImGui::SetWindowSize(w, size, ImGuiCond_Always);
    ImGui::SetWindowPos(w, ImVec2(vp->Pos.x + x * vp->Size.x, vp->Pos.y + y * vp->Size.y), ImGuiCond_Always);
}

void* readOpen(ImGuiContext*, ImGuiSettingsHandler*, const char* name) {
    Entry& e = g_saved[ImHashStr(name)];
    e.name = name;
    return &e;
}

void readLine(ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
    Entry& e = *static_cast<Entry*>(entry);
    if (std::sscanf(line, "Rect=%f,%f,%f,%f", &e.x, &e.y, &e.w, &e.h) == 4) e.valid = true;
}

void writeAll(ImGuiContext* ctx, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buf) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (vp->Size.x > 0.0f && vp->Size.y > 0.0f) {
        for (ImGuiWindow* w : ctx->Windows) { // the floating windows as they are now; the others keep their last entry
            if (!tracked(w)) continue;
            Entry& e = g_saved[w->ID];
            e.name = w->Name;
            e.x = (w->Pos.x - vp->Pos.x) / vp->Size.x;
            e.y = (w->Pos.y - vp->Pos.y) / vp->Size.y;
            e.w = w->SizeFull.x / vp->Size.x;
            e.h = w->SizeFull.y / vp->Size.y;
            e.valid = true;
        }
    }
    for (const auto& [id, e] : g_saved) {
        if (!e.valid) continue;
        buf->appendf("[%s][%s]\nRect=%.4f,%.4f,%.4f,%.4f\n\n", handler->TypeName, e.name.c_str(), e.x, e.y, e.w, e.h);
    }
}

// After NewFrame: windows seen for the first time take their saved fractions; on a resize, every
// floating window keeps the fractions it had of the old size.
void onNewFrame(ImGuiContext* ctx, ImGuiContextHook*) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (vp->Size.x <= 0.0f || vp->Size.y <= 0.0f) return;
    const ImVec2 old = g_lastSize;
    const bool resized = old.x > 0.0f && (old.x != vp->Size.x || old.y != vp->Size.y);
    g_lastSize = vp->Size;
    for (ImGuiWindow* w : ctx->Windows) {
        if (!tracked(w)) continue;
        if (!g_placed.contains(w->ID)) {
            g_placed.insert(w->ID);
            if (const auto it = g_saved.find(w->ID); it != g_saved.end() && it->second.valid) {
                const Entry& e = it->second;
                place(w, vp, e.x, e.y, e.w, e.h);
            }
        } else if (resized) {
            place(w, vp, (w->Pos.x - vp->Pos.x) / old.x, (w->Pos.y - vp->Pos.y) / old.y, w->SizeFull.x / old.x, w->SizeFull.y / old.y);
        }
    }
}

} // namespace

void install() {
    ImGuiSettingsHandler handler;
    handler.TypeName = "RelativeWindow";
    handler.TypeHash = ImHashStr("RelativeWindow");
    handler.ReadOpenFn = readOpen;
    handler.ReadLineFn = readLine;
    handler.WriteAllFn = writeAll;
    ImGui::AddSettingsHandler(&handler);
    ImGuiContextHook hook;
    hook.Type = ImGuiContextHookType_NewFramePost;
    hook.Callback = onNewFrame;
    ImGui::AddContextHook(ImGui::GetCurrentContext(), &hook);
}

} // namespace dangine::relwin
