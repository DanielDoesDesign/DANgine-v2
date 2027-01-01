// The resource picker (asset_picker.h): an asset field and the modal it opens.
#include <dangine/editor/asset_picker.h>

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/editor/audio_player.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/frames.h>
#include <dangine/editor/model_preview.h>
#include <dangine/renderer.h>

#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <map>

namespace fs = std::filesystem;

namespace dangine {

namespace {

constexpr int kAllSections = -2; // the section list's "All"

// A sheet as the picker shows it: its JSON and its image's size (a thumbnail is one cell of it).
struct SheetInfo {
    AssetSheet sheet;
    int imageW = 0, imageH = 0;
    bool ok = false;
};

struct Picker {
    std::string field;          // the field whose modal is open ("": none)
    ImGuiID popup = 0;          // the ImGui id of the one that opened it (a field may draw twice: a table's grid and its row form)
    AssetKinds kinds = 0;       // what it takes
    std::string selected;       // the asset picked in the modal, not taken yet
    std::string filter;
    int section = kAllSections; // kAllSections, kAssetsRoot, or a watched folder
    bool grid = true, preview = true, loaded = false;
    std::map<std::string, std::string> pending; // ed_pick: a field's next value
    std::map<std::string, SheetInfo> sheets;    // read once per opening
    ModelPreview model;                         // a selected model, turning (rendered by assetPickerRender)
    Picker() { model.spin = true; }
};
Picker& pk() {
    static Picker p;
    return p;
}
Renderer* g_renderer = nullptr;

void loadSettings() {
    Picker& p = pk();
    if (p.loaded) return;
    p.loaded = true;
    if (const nlohmann::json j = editorSettingsEntry("asset_picker"); j.is_object()) p.grid = j.value("grid", true), p.preview = j.value("preview", true);
}

void saveSettings() {
    if (const CVar* sc = cvars().find("script_active"); sc && sc->asBool()) return; // scenarios leave the file alone
    setEditorSettingsEntry("asset_picker", {{"grid", pk().grid}, {"preview", pk().preview}});
}

bool watchedPath(const std::string& path) { return !path.empty() && fs::path(path).is_absolute(); }

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string kindsText(AssetKinds kinds) {
    std::string out;
    for (AssetKind k : {AssetKind::Image, AssetKind::Sheet, AssetKind::Model, AssetKind::Sound})
        if (kinds & assetKindBit(k)) out += (out.empty() ? "" : ", ") + std::string(assetKindName(k));
    return out.empty() ? "nothing" : out;
}

const SheetInfo& sheetInfo(const std::string& name) {
    auto [it, fresh] = pk().sheets.try_emplace(name);
    if (fresh) {
        SheetInfo& s = it->second;
        s.ok = readAssetSheet(name, s.sheet) && assetImageSize(s.sheet.image, s.imageW, s.imageH) && s.imageW > 0 && s.imageH > 0;
    }
    return it->second;
}

// The clip a sheet shows: idle (else its first action), facing down (else its first direction).
const AssetSheet::Clip* shownClip(const AssetSheet& sheet, float* fps = nullptr) {
    const AssetSheet::Action* act = nullptr;
    for (const AssetSheet::Action& a : sheet.actions)
        if (a.name == "idle") act = &a;
    if (!act && !sheet.actions.empty()) act = &sheet.actions.front();
    if (!act || act->clips.empty()) return nullptr;
    if (fps) *fps = act->fps;
    for (const AssetSheet::Clip& c : act->clips)
        if (c.name == "down") return &c;
    return &act->clips.front();
}

// `w` x `h` fitted into the box a..b, centred, its aspect kept.
void fit(ImVec2 a, ImVec2 b, float w, float h, ImVec2& lo, ImVec2& hi) {
    const float s = std::min((b.x - a.x) / std::max(w, 1.0f), (b.y - a.y) / std::max(h, 1.0f));
    const ImVec2 size(w * s, h * s), c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    lo = ImVec2(c.x - size.x * 0.5f, c.y - size.y * 0.5f), hi = ImVec2(c.x + size.x * 0.5f, c.y + size.y * 0.5f);
}

// The asset's picture in a..b: an image whole, a sheet's shown clip at `frame`, a mark for the rest.
void picture(ImDrawList* dl, const AssetEntry& e, ImVec2 a, ImVec2 b, int frame = 0) {
    const auto mark = [&](const char* text, ImU32 bg) {
        dl->AddRectFilled(a, b, bg);
        const ImVec2 ts = ImGui::CalcTextSize(text);
        dl->AddText(ImVec2((a.x + b.x - ts.x) * 0.5f, (a.y + b.y - ts.y) * 0.5f), IM_COL32(230, 230, 240, 255), text);
    };
    if (e.kind == AssetKind::Model) return mark("3D", IM_COL32(50, 70, 100, 255));
    if (e.kind == AssetKind::Sound) return mark("snd", IM_COL32(70, 50, 90, 255));
    std::string image = e.name;
    float w = 0.0f, h = 0.0f;
    ImVec2 uv0(0, 0), uv1(1, 1);
    if (e.kind == AssetKind::Sheet) {
        const SheetInfo& s = sheetInfo(e.name);
        const AssetSheet::Clip* c = s.ok ? shownClip(s.sheet) : nullptr;
        if (!c) return mark("?", IM_COL32(90, 40, 40, 255));
        image = s.sheet.image;
        const float cw = static_cast<float>(s.sheet.cellW) / s.imageW, ch = static_cast<float>(s.sheet.cellH) / s.imageH;
        uv0 = ImVec2(cw * static_cast<float>(frame % c->frames), ch * static_cast<float>(c->row));
        uv1 = ImVec2(uv0.x + cw, uv0.y + ch);
        w = static_cast<float>(s.sheet.cellW), h = static_cast<float>(s.sheet.cellH);
    } else {
        int iw = 0, ih = 0;
        assetImageSize(image, iw, ih);
        w = static_cast<float>(iw), h = static_cast<float>(ih);
    }
    const TextureHandle tex = assetTexture(g_renderer, image);
    if (!tex || w <= 0.0f || h <= 0.0f) return mark("?", IM_COL32(90, 40, 40, 255));
    ImVec2 lo, hi;
    fit(a, b, w, h, lo, hi);
    g_renderer->imguiNearest(dl, true); // pixel art: nearest, shrunk too
    dl->AddImage(static_cast<ImTextureID>(g_renderer->imguiTexture(tex)), lo, hi, uv0, uv1);
    g_renderer->imguiNearest(dl, false);
}

bool listed(const Picker& p, const AssetEntry& e, const std::string& needle) {
    if (!(p.kinds & assetKindBit(e.kind))) return false;
    if (p.section != kAllSections && e.root != p.section) return false;
    return needle.empty() || lower(e.label).find(needle) != std::string::npos;
}

// The sections at the left: All, each watched folder (in the watched colour), assets.
void sectionsPanel(Picker& p) {
    const auto count = [&](int sec) {
        int n = 0;
        for (const AssetEntry& e : assetEntries()) n += (p.kinds & assetKindBit(e.kind)) && (sec == kAllSections || e.root == sec);
        return n;
    };
    if (ImGui::Selectable(std::format("All ({})", count(kAllSections)).c_str(), p.section == kAllSections)) p.section = kAllSections;
    const std::vector<std::string>& folders = watchedAssetFolders();
    for (int i = 0; i < static_cast<int>(folders.size()); ++i) {
        ImGui::PushStyleColor(ImGuiCol_Text, assetWatchedColour());
        const std::string label = std::format("{} ({}{})###f{}", assetFolderLabel(folders[static_cast<std::size_t>(i)]), count(i),
                                              watchedAssetFolderMissing(static_cast<std::size_t>(i)) ? ", missing" : "", i);
        if (ImGui::Selectable(label.c_str(), p.section == i)) p.section = i;
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip("%s\nA watched folder: a file picked here is kept by its full path, on this machine only", folders[static_cast<std::size_t>(i)].c_str());
    }
    if (ImGui::Selectable(std::format("assets ({})", count(kAssetsRoot)).c_str(), p.section == kAssetsRoot)) p.section = kAssetsRoot;
}

// The assets of the section picked, as a list or a grid. A click selects, a double click picks.
bool itemsPanel(Picker& p) {
    const std::string needle = lower(p.filter);
    const float em = ImGui::GetFontSize();
    bool picked = false;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const auto click = [&](const AssetEntry& e) {
        if (ImGui::IsItemClicked()) p.selected = e.name;
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) p.selected = e.name, picked = true;
        ImGui::SetItemTooltip("%s", e.name.c_str());
    };
    int shown = 0;
    if (p.grid) {
        const float cell = em * 5.5f, gap = ImGui::GetStyle().ItemSpacing.x;
        const int columns = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + gap) / (cell + gap)));
        for (const AssetEntry& e : assetEntries()) {
            if (!listed(p, e, needle)) continue;
            if (shown++ % columns) ImGui::SameLine();
            ImGui::PushID(e.name.c_str());
            const ImVec2 at = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("##cell", ImVec2(cell, cell + em * 1.3f));
            click(e);
            const bool on = e.name == p.selected, hovered = ImGui::IsItemHovered();
            if (on || hovered) dl->AddRectFilled(at, ImVec2(at.x + cell, at.y + cell + em * 1.3f), ImGui::GetColorU32(on ? ImGuiCol_Header : ImGuiCol_HeaderHovered));
            if (ImGui::IsItemVisible()) {
                const float pad = em * 0.3f;
                picture(dl, e, ImVec2(at.x + pad, at.y + pad), ImVec2(at.x + cell - pad, at.y + cell - pad));
                const std::string leaf = fs::path(e.label).filename().string();
                const ImU32 text = e.root >= 0 ? ImGui::GetColorU32(assetWatchedColour()) : ImGui::GetColorU32(ImGuiCol_Text);
                dl->PushClipRect(ImVec2(at.x + 2, at.y + cell), ImVec2(at.x + cell - 2, at.y + cell + em * 1.3f), true);
                const float tw = ImGui::CalcTextSize(leaf.c_str()).x;
                dl->AddText(ImVec2(at.x + std::max(2.0f, (cell - tw) * 0.5f), at.y + cell), text, leaf.c_str());
                dl->PopClipRect();
            }
            ImGui::PopID();
        }
    } else {
        const float thumb = em * 1.8f;
        for (const AssetEntry& e : assetEntries()) {
            if (!listed(p, e, needle)) continue;
            ++shown;
            ImGui::PushID(e.name.c_str());
            const ImVec2 at = ImGui::GetCursorScreenPos();
            if (e.root >= 0) ImGui::PushStyleColor(ImGuiCol_Text, assetWatchedColour());
            ImGui::Selectable(("##row"), e.name == p.selected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, thumb));
            click(e);
            if (ImGui::IsItemVisible()) {
                picture(dl, e, at, ImVec2(at.x + thumb, at.y + thumb));
                dl->AddText(ImVec2(at.x + thumb + em * 0.5f, at.y + (thumb - em) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text),
                            std::format("{}   ({})", e.label, assetKindName(e.kind)).c_str());
            }
            if (e.root >= 0) ImGui::PopStyleColor();
            ImGui::PopID();
        }
    }
    if (!shown) ImGui::TextDisabled("No %s here%s.", kindsText(p.kinds).c_str(), p.filter.empty() ? "" : " matching the search");
    return picked;
}

// The selected asset, big: an image whole, a sheet's clip playing (idle facing down), its actions.
void previewPanel(Picker& p) {
    const AssetEntry* e = p.selected.empty() ? nullptr : findAssetEntry(p.selected);
    if (!e) return ImGui::TextDisabled(p.selected.empty() ? "Pick an asset to see it here." : "Not in the index: %s", p.selected.c_str());
    ImGui::TextWrapped("%s", e->label.c_str());
    ImGui::TextDisabled("%s%s", assetKindName(e->kind), e->root >= 0 ? ", a watched folder's: this machine only" : "");
    const float em = ImGui::GetFontSize();
    const float side = std::min(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y * 0.6f);
    if (e->kind == AssetKind::Sound) {
        if (ImGui::Button("Play")) playAudio(e->audio);
        return;
    }
    if (e->kind == AssetKind::Model) { // turning; drag to orbit, wheel to zoom
        p.model.show(e->name);
        ImGui::BeginChild("##model", ImVec2(side, side));
        p.model.view(g_renderer, false);
        ImGui::EndChild();
        ImGui::Checkbox("Turntable", &p.model.spin);
        ImGui::SameLine();
        ImGui::Checkbox("Wireframe", &p.model.wire);
        ImGui::SameLine();
        if (ImGui::Button("Reset view")) p.model.resetView();
        ImGui::TextDisabled("drag: orbit, wheel: zoom");
        if (!p.model.info.empty()) ImGui::TextWrapped("%s", p.model.info.c_str());
        return;
    }
    int frame = 0;
    const SheetInfo* sheet = e->kind == AssetKind::Sheet ? &sheetInfo(e->name) : nullptr;
    if (sheet && sheet->ok) {
        float fps = 8.0f;
        if (shownClip(sheet->sheet, &fps)) frame = static_cast<int>(ImGui::GetTime() * fps);
        editor::keepFramesComing(); // it animates: no idling for input
    }
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(side, side));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(at, ImVec2(at.x + side, at.y + side), IM_COL32(40, 42, 48, 255));
    picture(dl, *e, ImVec2(at.x + em * 0.5f, at.y + em * 0.5f), ImVec2(at.x + side - em * 0.5f, at.y + side - em * 0.5f), frame);
    if (sheet && sheet->ok) {
        const AssetSheet& s = sheet->sheet;
        ImGui::Text("cells %d x %d, pivot %d, %d", s.cellW, s.cellH, s.pivotX, s.pivotY);
        ImGui::SeparatorText("Actions");
        for (const AssetSheet::Action& a : s.actions)
            ImGui::BulletText("%s  (%zu directions, %d frames, %g fps%s)", a.name.c_str(), a.clips.size(), a.clips.empty() ? 0 : a.clips.front().frames,
                              a.fps, a.loop ? "" : ", once");
    } else if (e->kind == AssetKind::Image) {
        int w = 0, h = 0;
        if (assetImageSize(e->name, w, h)) ImGui::Text("%d x %d", w, h);
    }
}

// The modal, while open for `p.field`. True when a pick was made (`out` holds it).
bool pickerModal(Picker& p, std::string& out) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(vp->Size.x * 0.8f, vp->Size.y * 0.8f), ImGuiCond_Always); // 80% of the window, following it
    const std::string title = std::format("Pick: {}###asset_picker", kindsText(p.kinds));
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
        p.field.clear();
        return false;
    }
    if (pollWatchedAssetFolders()) p.sheets.clear();
    const float em = ImGui::GetFontSize();
    const ImGuiStyle& style = ImGui::GetStyle();
    bool picked = false, closed = false;
    // The top bar: search, List / Grid, Preview, Refresh.
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(em * 18.0f);
    ImGui::InputTextWithHint("##search", "search", &p.filter);
    ImGui::SameLine();
    if (ImGui::RadioButton("List", !p.grid)) p.grid = false, saveSettings();
    ImGui::SameLine();
    if (ImGui::RadioButton("Grid", p.grid)) p.grid = true, saveSettings();
    ImGui::SameLine();
    if (ImGui::Checkbox("Preview", &p.preview)) saveSettings();
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) rescanAssets(), p.sheets.clear();
    ImGui::Separator();
    // The body: sections, the assets, the preview.
    const float footer = ImGui::GetFrameHeightWithSpacing() + style.ItemSpacing.y;
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float bodyH = std::max(avail.y - footer, em * 4.0f);
    const float leftW = std::max(em * 10.0f, avail.x * 0.16f), previewW = p.preview ? std::max(em * 14.0f, avail.x * 0.3f) : 0.0f;
    ImGui::BeginChild("##sections", ImVec2(leftW, bodyH), ImGuiChildFlags_Borders);
    sectionsPanel(p);
    ImGui::EndChild();
    ImGui::SameLine();
    const float itemsW = avail.x - leftW - previewW - style.ItemSpacing.x * (p.preview ? 2.0f : 1.0f);
    ImGui::BeginChild("##items", ImVec2(itemsW, bodyH), ImGuiChildFlags_Borders);
    picked = itemsPanel(p);
    ImGui::EndChild();
    if (p.preview) {
        ImGui::SameLine();
        ImGui::BeginChild("##preview", ImVec2(0, bodyH), ImGuiChildFlags_Borders);
        previewPanel(p);
        ImGui::EndChild();
    }
    // The footer: (none), what is selected, OK / Cancel.
    if (ImGui::Button("(none)")) p.selected.clear(), picked = true;
    ImGui::SetItemTooltip("Clear the field");
    ImGui::SameLine();
    if (watchedPath(p.selected)) ImGui::TextColored(assetWatchedColour(), "%s  (this machine only)", p.selected.c_str());
    else ImGui::TextDisabled("%s", p.selected.empty() ? "nothing selected" : p.selected.c_str());
    const float buttons = ImGui::CalcTextSize("OK").x + ImGui::CalcTextSize("Cancel").x + style.FramePadding.x * 4.0f + style.ItemSpacing.x + em * 2.0f;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - buttons));
    ImGui::BeginDisabled(p.selected.empty());
    if (ImGui::Button("OK", ImVec2(ImGui::CalcTextSize("OK").x + em * 2.0f, 0))) picked = true;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) closed = true;
    if (picked || closed) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    if (picked) out = p.selected;
    if (picked || closed) p.field.clear();
    return picked;
}

} // namespace

void setAssetPickerRenderer(Renderer* r) { g_renderer = r; }

void assetPickerRender(Renderer& r) {
    Picker& p = pk();
    if (!p.model.seen()) p.model.show(""); // not on screen: freed
    p.model.render(r);
}

AssetKinds assetKindsFromText(std::string_view text) {
    AssetKinds out = 0;
    for (AssetKind k : {AssetKind::Image, AssetKind::Sheet, AssetKind::Model, AssetKind::Sound})
        for (std::size_t at = 0; at <= text.size();) {
            const std::size_t end = std::min(text.find(',', at), text.size());
            std::string_view part = text.substr(at, end - at);
            while (!part.empty() && part.front() == ' ') part.remove_prefix(1);
            while (!part.empty() && part.back() == ' ') part.remove_suffix(1);
            if (part == assetKindName(k)) out |= assetKindBit(k);
            at = end + 1;
        }
    return out;
}

ImVec4 assetWatchedColour() { return editorTheme() == 1 ? ImVec4(0.0f, 0.45f, 0.52f, 1.0f) : ImVec4(0.35f, 0.82f, 0.88f, 1.0f); }

bool assetField(const char* id, std::string& path, AssetKinds kinds) {
    Picker& p = pk();
    loadSettings();
    bool changed = false;
    if (const auto it = p.pending.find(id); it != p.pending.end()) { // ed_pick
        changed = path != it->second;
        path = it->second;
        p.pending.erase(it);
    }
    ImGui::PushID(id);
    const ImGuiStyle& style = ImGui::GetStyle();
    const float button = ImGui::CalcTextSize("...").x + style.FramePadding.x * 2.0f;
    ImGui::SetNextItemWidth(std::max(1.0f, ImGui::GetContentRegionAvail().x - button - style.ItemInnerSpacing.x));
    const bool watched = watchedPath(path);
    if (watched) ImGui::PushStyleColor(ImGuiCol_Text, assetWatchedColour());
    std::string shown = path.empty() ? "(none)" : path;
    ImGui::InputText("##path", &shown, ImGuiInputTextFlags_ReadOnly);
    if (watched) ImGui::PopStyleColor();
    if (!path.empty()) ImGui::SetItemTooltip("%s%s", path.c_str(), watched ? "\nA watched folder's file: this machine only" : "");
    ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
    if (ImGui::Button("...")) {
        p.field = id, p.kinds = kinds, p.selected = path, p.sheets.clear();
        // Open where the current file is: its watched folder, else all.
        p.section = kAllSections;
        if (const AssetEntry* e = path.empty() ? nullptr : findAssetEntry(path)) p.section = e->root >= 0 ? e->root : kAllSections;
        ImGui::OpenPopup("###asset_picker");
        p.popup = ImGui::GetID("###asset_picker");
    }
    ImGui::SetItemTooltip("Pick %s", kindsText(kinds).c_str());
    if (p.field == id && p.popup == ImGui::GetID("###asset_picker")) {
        std::string out;
        if (pickerModal(p, out) && out != path) path = out, changed = true;
    }
    ImGui::PopID();
    return changed;
}

void registerAssetPickerCommands() {
    console().addCommand("ed_pick", "ed_pick [<field> <path|none>]: the resource picker: what is open (its field, kinds, selection, assets listed); with a field, pick for it as a click would (taken the next time it draws)",
                         [](const Console::Args& a, std::string& out) {
                             Picker& p = pk();
                             if (a.size() > 2) {
                                 p.pending[a[1]] = a[2] == "none" ? std::string() : a[2];
                                 out += std::format("{} <- {}\n", a[1], a[2]);
                             }
                             if (p.field.empty()) return void(out += "no picker open\n");
                             const std::string needle = lower(p.filter);
                             int n = 0;
                             for (const AssetEntry& e : assetEntries()) n += listed(p, e, needle);
                             out += std::format("open: {} ({}), {} listed, {} view, preview {}, selected {}\n", p.field, kindsText(p.kinds), n,
                                                p.grid ? "grid" : "list", p.preview ? "on" : "off", p.selected.empty() ? "nothing" : p.selected);
                         });
}

} // namespace dangine
