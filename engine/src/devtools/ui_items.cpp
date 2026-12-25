#include "devtools/ui_items.h"

// The status flags (checkable, opened...) exist only with the hooks on, as Dear ImGui was compiled.
#ifndef IMGUI_ENABLE_TEST_ENGINE
#define IMGUI_ENABLE_TEST_ENGINE
#endif
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <format>
#include <unordered_map>
#include <vector>

namespace dangine::uiitems {
namespace {

using json = nlohmann::json;

struct Item {
    ImGuiID id = 0;
    std::string window; // the window it was added to (child windows: "Parent/child_ID")
    ImRect rect, clip;  // the widget, and its window's clip rectangle then
    std::string label;  // as given to ImGui ("Save##file"); empty: no label reported
    ImGuiItemStatusFlags status = 0;
};

struct Frames {
    std::vector<Item> building, last; // this frame's, and the last complete one's
    std::unordered_map<ImGuiID, std::size_t> index; // building: id -> its latest entry
    bool installed = false;
};

Frames& frames() {
    static Frames f;
    return f;
}

std::string display(const std::string& label) { // "Save##file" -> "Save"; "##canvas" -> ""
    const std::size_t hash = label.find("##");
    return hash == std::string::npos ? label : label.substr(0, hash);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool contains(const std::string& text, const std::string& part) { return part.empty() || lower(text).find(lower(part)) != std::string::npos; }

json rectJson(const ImRect& r) {
    return json::array({std::lround(r.Min.x), std::lround(r.Min.y), std::lround(r.GetWidth()), std::lround(r.GetHeight())});
}

ImRect screen() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    return {vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y)};
}

// How much of `r` lies outside `bounds`, per side (pixels), only the sides that do.
json outside(const ImRect& r, const ImRect& bounds) {
    json out = json::object();
    if (r.Min.x < bounds.Min.x) out["left"] = std::lround(bounds.Min.x - r.Min.x);
    if (r.Max.x > bounds.Max.x) out["right"] = std::lround(r.Max.x - bounds.Max.x);
    if (r.Min.y < bounds.Min.y) out["top"] = std::lround(bounds.Min.y - r.Min.y);
    if (r.Max.y > bounds.Max.y) out["bottom"] = std::lround(r.Max.y - bounds.Max.y);
    return out;
}

float visibleFraction(const Item& it) {
    ImRect v = it.rect;
    v.ClipWith(it.clip);
    v.ClipWith(screen());
    const float area = it.rect.GetWidth() * it.rect.GetHeight();
    if (area <= 0.0f) return 1.0f;
    return std::max(0.0f, v.GetWidth()) * std::max(0.0f, v.GetHeight()) / area;
}

json states(ImGuiItemStatusFlags s) {
    json out = json::array();
    if (s & ImGuiItemStatusFlags_HoveredRect) out.push_back("hovered");
    if (s & ImGuiItemStatusFlags_Checkable) out.push_back(s & ImGuiItemStatusFlags_Checked ? "checked" : "unchecked");
    if (s & ImGuiItemStatusFlags_Openable) out.push_back(s & ImGuiItemStatusFlags_Opened ? "open" : "closed");
    if (s & ImGuiItemStatusFlags_Inputable) out.push_back("input");
    return out;
}

bool drawn(const ImGuiWindow* w) { return w->WasActive || w->Active; }

std::string windowName(const ImGuiWindow* w) { return w ? display(w->Name).empty() ? w->Name : display(w->Name) : std::string(); }

} // namespace

void install() {
    ImGuiContext& g = *GImGui;
    if (frames().installed) return;
    frames().installed = true;
    ImGuiContextHook pre;
    pre.Type = ImGuiContextHookType_NewFramePre;
    pre.Callback = [](ImGuiContext*, ImGuiContextHook*) { // the frame just drawn becomes "last"
        Frames& f = frames();
        f.last.swap(f.building);
        f.building.clear();
        f.index.clear();
    };
    ImGui::AddContextHook(&g, &pre);
    ImGuiContextHook post;
    post.Type = ImGuiContextHookType_NewFramePost;
    post.Callback = [](ImGuiContext* ctx, ImGuiContextHook*) { ctx->TestEngineHookItems = true; };
    ImGui::AddContextHook(&g, &post);
    g.TestEngineHookItems = true;
}

json snapshot(const std::string& window, const std::string& label, bool windowsOnly) {
    ImGuiContext& g = *GImGui;
    const ImRect scr = screen();
    json out;
    out["screen"] = rectJson(scr);
    json windows = json::array();
    for (const ImGuiWindow* w : g.Windows) {
        const bool docked = w->DockNode != nullptr;
        if (!drawn(w) && !docked) continue; // not shown last frame (and not a tab waiting behind another)
        if ((w->Flags & ImGuiWindowFlags_Tooltip) || !contains(w->Name, window)) continue;
        json j;
        j["name"] = windowName(w);
        j["rect"] = rectJson(w->Rect());
        if (!drawn(w)) j["hidden"] = true;
        if (w->Collapsed) j["collapsed"] = true;
        if ((w->Flags & ImGuiWindowFlags_ChildWindow) && w->ParentWindow) j["child_of"] = windowName(w->ParentWindow);
        if (const json off = outside(w->Rect(), scr); !off.empty()) j["off_screen"] = off;
        if (docked) {
            const ImGuiDockNode* n = w->DockNode;
            json d;
            d["node"] = std::format("{:08X}", n->ID);
            d["node_rect"] = rectJson(ImRect(n->Pos, ImVec2(n->Pos.x + n->Size.x, n->Pos.y + n->Size.y)));
            d["tab_shown"] = n->VisibleWindow == w; // the visible one of the node's windows
            if (n->IsNoTabBar() || n->IsHiddenTabBar()) d["tab_bar"] = false; // hidden (NoTabBar / HiddenTabBar): no tab strip above it
            if (n->IsCentralNode()) d["central"] = true; // a dock space's central node: kept (as a hole) even with nothing in it
            if (n->VisibleWindow && n->VisibleWindow != w) d["behind"] = windowName(n->VisibleWindow);
            if (n->Windows.Size > 1) {
                json tabs = json::array();
                for (const ImGuiWindow* t : n->Windows) tabs.push_back(windowName(t));
                d["tabs"] = tabs;
            }
            j["dock"] = d;
        }
        windows.push_back(j);
    }
    out["windows"] = windows;
    if (!windowsOnly) {
        json items = json::array();
        for (const Item& it : frames().last) {
            if (it.label.empty() || !contains(it.window, window) || !contains(display(it.label), label)) continue;
            json j;
            j["label"] = display(it.label).empty() ? it.label : display(it.label);
            j["window"] = display(it.window).empty() ? it.window : display(it.window);
            j["rect"] = rectJson(it.rect);
            if (const float v = visibleFraction(it); v < 0.999f) j["visible"] = std::round(v * 100.0f) / 100.0f; // clipped by its window or the screen
            if (const json s = states(it.status); !s.empty()) j["state"] = s;
            items.push_back(j);
        }
        out["items"] = items;
    }
    return out;
}

std::optional<ImVec2> find(const std::string& label, const std::string& window, int index, std::string& why) {
    std::vector<const Item*> exact, partial;
    for (const Item& it : frames().last) {
        if (it.label.empty() || !contains(it.window, window)) continue;
        const std::string shown = display(it.label);
        if (shown == label || it.label == label) exact.push_back(&it);
        else if (!label.empty() && contains(shown, label)) partial.push_back(&it);
    }
    const std::vector<const Item*>& pool = !exact.empty() ? exact : partial;
    if (pool.empty()) {
        why = std::format("no widget labelled '{}'{} last frame (ui_items lists them)", label, window.empty() ? "" : " in '" + window + "'");
        return std::nullopt;
    }
    if (pool.size() > 1 && index < 0) {
        why = std::format("{} widgets match '{}'; give `in` (a window) or `index`:", pool.size(), label);
        for (std::size_t i = 0; i < pool.size(); ++i)
            why += std::format("\n  [{}] '{}' in {} at ({:.0f}, {:.0f})", i, display(pool[i]->label), pool[i]->window, pool[i]->rect.Min.x, pool[i]->rect.Min.y);
        return std::nullopt;
    }
    const std::size_t pick = index < 0 ? 0 : static_cast<std::size_t>(index);
    if (pick >= pool.size()) {
        why = std::format("index {} is past the {} matches", index, pool.size());
        return std::nullopt;
    }
    const Item& it = *pool[pick];
    ImRect v = it.rect;
    v.ClipWith(it.clip);
    v.ClipWith(screen());
    if (v.GetWidth() <= 0.0f || v.GetHeight() <= 0.0f) {
        why = std::format("'{}' in {} is clipped out of view (scrolled, behind a tab or off screen)", display(it.label), it.window);
        return std::nullopt;
    }
    return v.GetCenter(); // the middle of its visible part
}

} // namespace dangine::uiitems

// Dear ImGui's test engine hooks (imgui_internal.h), called from inside ImGui while it builds a frame.
void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData* item) {
    using namespace dangine::uiitems;
    if (id == 0 || !ctx->CurrentWindow) return;
    auto& f = frames();
    Item it;
    it.id = id;
    it.window = ctx->CurrentWindow->Name;
    it.rect = bb;
    it.clip = ctx->CurrentWindow->ClipRect;
    if (item) it.status = item->StatusFlags;
    f.index[id] = f.building.size();
    f.building.push_back(std::move(it));
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext*, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
    using namespace dangine::uiitems;
    auto& f = frames();
    const auto at = f.index.find(id);
    if (at == f.index.end()) return;
    Item& it = f.building[at->second];
    if (label) it.label = label;
    it.status |= flags;
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID) { return nullptr; }
