#include "ui/console_view.h"

#include "ui/boxed_art.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/files.h>
#include <dangine/log.h>

#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace dangine {

ConsoleView& consoleView() {
    static ConsoleView view;
    return view;
}

namespace {

constexpr std::size_t kHistoryLines = 1000; // limbo_console.cfg's history_lines
constexpr const char* kHistoryFile = "console_history.txt";
constexpr const char* kAutoexec = "autoexec.cfg";

std::filesystem::path besideExe(const char* name) { return std::filesystem::path(executableDir()) / name; }

std::vector<std::string> completions(std::string_view prefix) {
    std::vector<std::string> out;
    for (const auto& [name, help] : console().commandList()) {
        if (name.starts_with(prefix)) out.push_back(name);
    }
    for (const auto& [name, line] : console().aliases()) {
        if (name.starts_with(prefix)) out.push_back(name);
    }
    for (const CVar* v : cvars().list()) {
        if (v->name.starts_with(prefix)) out.push_back(v->name);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// G_Logger's level colours (grey, green, yellow, red) for the tag; warnings and errors colour the text too.
ImVec4 levelColour(log::Level l) {
    switch (l) {
    case log::Level::Debug: return {0.6f, 0.6f, 0.6f, 1.0f};
    case log::Level::Info: return {0.45f, 0.85f, 0.45f, 1.0f};
    case log::Level::Warn: return {1.0f, 0.82f, 0.35f, 1.0f};
    case log::Level::Error: return {1.0f, 0.45f, 0.4f, 1.0f};
    }
    return {1, 1, 1, 1};
}

void drawEntry(const log::Entry& e) {
    const bool echo = e.category == "general" && e.text.starts_with("> "); // what you typed
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.52f, 1.0f));
    ImGui::Text("[%9.3f]", e.time);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (e.category != "general") {
        std::string tag = e.category;
        std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        ImGui::PushStyleColor(ImGuiCol_Text, levelColour(e.level));
        ImGui::Text("[%s]", tag.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine();
    }
    const ImVec4 text = echo ? ImVec4(0.95f, 0.75f, 0.35f, 1.0f)
                        : e.level >= log::Level::Warn ? levelColour(e.level)
                        : e.level == log::Level::Debug ? ImVec4(0.66f, 0.66f, 0.64f, 1.0f)
                                                       : ImVec4(0.86f, 0.86f, 0.82f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, text);
    ImGui::TextUnformatted(e.text.c_str());
    ImGui::PopStyleColor();
    if (e.repeats > 1) {
        ImGui::SameLine();
        ImGui::TextDisabled("(x%d)", e.repeats);
    }
}

// One UTF-8 code point from `s` at `i` (advances i).
unsigned nextCodepoint(const std::string& s, std::size_t& i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    unsigned cp = c, extra = 0;
    if (c >= 0xF0) cp = c & 0x07, extra = 3;
    else if (c >= 0xE0) cp = c & 0x0F, extra = 2;
    else if (c >= 0xC0) cp = c & 0x1F, extra = 1;
    ++i;
    for (; extra > 0 && i < s.size(); --extra, ++i) cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);
    return cp;
}

// The title in LimboConsole's boxed letters, drawn as blocks (no font needs the glyphs).
void drawGreeting(const std::string& title) {
    const std::array<std::string, 2> rows = boxedArt(title);
    const float fs = ImGui::GetFontSize();
    const ImVec2 cell(fs * 0.7f, fs * 1.3f);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 ink = IM_COL32(240, 190, 80, 255), shade1 = IM_COL32(240, 190, 80, 40), shade2 = IM_COL32(240, 190, 80, 80);
    float width = 0.0f;
    for (int r = 0; r < 2; ++r) {
        float x = at.x;
        const float y = at.y + r * cell.y;
        for (std::size_t i = 0; i < rows[static_cast<std::size_t>(r)].size();) {
            const unsigned cp = nextCodepoint(rows[static_cast<std::size_t>(r)], i);
            const ImVec2 a(x, y), b(x + cell.x, y + cell.y), mid(x + cell.x, y + cell.y * 0.5f);
            switch (cp) {
            case 0x2588: dl->AddRectFilled(a, b, ink); break;                           // █
            case 0x2580: dl->AddRectFilled(a, mid, ink); break;                         // ▀
            case 0x2584: dl->AddRectFilled({x, y + cell.y * 0.5f}, b, ink); break;      // ▄
            case 0x2591: dl->AddRectFilled(a, b, shade1); break;                        // ░
            case 0x2592: dl->AddRectFilled(a, b, shade2); break;                        // ▒
            default: break;
            }
            x += cell.x;
        }
        width = std::max(width, x - at.x);
    }
    ImGui::Dummy(ImVec2(width, cell.y * 2.0f + fs * 0.3f));
    ImGui::TextDisabled("Type 'help' or 'commands'. Tab completes, Up/Down and Ctrl+R search the history, ` closes.");
    ImGui::TextDisabled("-----");
}

} // namespace

void ConsoleView::start(const std::string& title, bool persist) {
    title_ = title;
    persist_ = persist;
    if (!persist) return;
    std::ifstream in(besideExe(kHistoryFile));
    for (std::string l; std::getline(in, l);)
        if (!l.empty()) history_.push_back(l);
    if (history_.size() > kHistoryLines) history_.erase(history_.begin(), history_.end() - static_cast<std::ptrdiff_t>(kHistoryLines));
    const std::filesystem::path autoexec = besideExe(kAutoexec);
    if (!std::filesystem::exists(autoexec)) { // autoexec_auto_create
        std::ofstream(autoexec) << "# Console commands run at every start (one per line), e.g.\n# log filter stdout level info\n";
    }
    std::string out;
    console().execFile(autoexec.string(), out);
    std::stringstream lines(out);
    for (std::string l; std::getline(lines, l);) log::info("  {}", l);
}

void ConsoleView::clear() {
    const std::vector<log::Entry> newest = log::entries(0, 1);
    clearedAt_ = newest.empty() ? 1 : newest.back().seq; // never 0: the greeting goes too
}

void ConsoleView::eraseHistory() {
    history_.clear();
    historyPos_ = -1;
    if (persist_) {
        std::error_code ec;
        std::filesystem::remove(besideExe(kHistoryFile), ec);
    }
}

void ConsoleView::saveHistory() const {
    if (!persist_) return;
    std::ofstream out(besideExe(kHistoryFile), std::ios::trunc);
    for (const std::string& l : history_) out << l << '\n';
}

void ConsoleView::submit(const std::string& line) {
    if (line.empty()) return;
    log::info("> {}", line);
    std::stringstream out(console().exec(line));
    for (std::string l; std::getline(out, l);) log::info("  {}", l);
    if (history_.empty() || history_.back() != line) history_.push_back(line);
    if (history_.size() > kHistoryLines) history_.erase(history_.begin());
    historyPos_ = -1;
    saveHistory();
}

int ConsoleView::inputCallback(ImGuiInputTextCallbackData* data) {
    ConsoleView& self = *static_cast<ConsoleView*>(data->UserData);
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter) {
        return data->EventChar == '`' || data->EventChar == '~'; // the toggle key never types
    }
    if (data->EventFlag == ImGuiInputTextFlags_CallbackHistory && !self.history_.empty()) {
        const int n = static_cast<int>(self.history_.size());
        if (data->EventKey == ImGuiKey_UpArrow) self.historyPos_ = self.historyPos_ < 0 ? n - 1 : std::max(0, self.historyPos_ - 1);
        if (data->EventKey == ImGuiKey_DownArrow) self.historyPos_ = self.historyPos_ < 0 || self.historyPos_ + 1 >= n ? -1 : self.historyPos_ + 1;
        data->DeleteChars(0, data->BufTextLen);
        if (self.historyPos_ >= 0) data->InsertChars(0, self.history_[static_cast<std::size_t>(self.historyPos_)].c_str());
    }
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion) {
        const std::string text(data->Buf, static_cast<std::size_t>(data->BufTextLen));
        // The first word: commands, aliases and cvars. After it: the history lines that start the same
        // (LimboConsole's autocomplete_use_history_with_matches).
        std::vector<std::string> found;
        if (text.find(' ') == std::string::npos) found = completions(text);
        else {
            for (auto it = self.history_.rbegin(); it != self.history_.rend(); ++it)
                if (it->starts_with(text) && *it != text && std::find(found.begin(), found.end(), *it) == found.end()) found.push_back(*it);
        }
        if (found.size() == 1) {
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, (found[0] + (text.find(' ') == std::string::npos ? " " : "")).c_str());
        } else if (found.size() > 1) {
            std::string common = found[0]; // extend to the longest shared prefix, list the rest
            for (const std::string& f : found) {
                std::size_t k = 0;
                while (k < common.size() && k < f.size() && common[k] == f[k]) ++k;
                common.resize(k);
            }
            if (common.size() > text.size()) {
                data->DeleteChars(0, data->BufTextLen);
                data->InsertChars(0, common.c_str());
            }
            std::string all;
            for (std::size_t i = 0; i < found.size() && i < 24; ++i) all += found[i] + "  ";
            log::info("  {}", all);
        }
    }
    return 0;
}

void ConsoleView::draw(float dt) {
    slide_ = std::clamp(slide_ + (open_ ? dt : -dt) * 5.0f, 0.0f, 1.0f); // limbo_console.cfg's open_speed
    if (slide_ <= 0.0f) return;
    const ImGuiIO& io = ImGui::GetIO();
    const CVar* heightVar = cvars().find("con_height");
    const CVar* opacityVar = cvars().find("con_opacity");
    const float eased = 1.0f - (1.0f - slide_) * (1.0f - slide_);
    const float height = std::floor(io.DisplaySize.y * std::clamp(heightVar ? heightVar->asFloat() : 0.9f, 0.2f, 1.0f) * eased);
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, height));
    ImGui::SetNextWindowBgAlpha(std::clamp(opacityVar ? opacityVar->asFloat() : 0.9f, 0.2f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    const CVar* fontSize = cvars().find("con_font_size");
    ImGui::PushFont(nullptr, std::clamp(fontSize ? fontSize->asFloat() : 20.0f, 8.0f, 64.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoFocusOnAppearing;
    if (ImGui::Begin("##console", nullptr, flags)) {
        const float listWidth = std::min(300.0f, io.DisplaySize.x * 0.3f);
        const float inputHeight = ImGui::GetFrameHeightWithSpacing();

        // The filters: a level and up, and text in the line.
        static const char* kLevels[] = {"debug", "info", "warning", "error"};
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        ImGui::Combo("##level", &minLevel_, kLevels, 4);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
        ImGui::InputTextWithHint("##textfilter", "filter lines (text or [CATEGORY])", textFilter_, sizeof(textFilter_));
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear")) clear();
        ImGui::SameLine();
        ImGui::TextDisabled("console output: %s and up (log filter console ...)", log::levelName(log::outputLevel(log::Output::Console)));

        // Scrollback: the engine log (command echoes and output are logged too).
        ImGui::BeginChild("##log", ImVec2(-listWidth - 8.0f, -inputHeight), ImGuiChildFlags_None);
        if (!clearedAt_ && !title_.empty()) drawGreeting(title_);
        const std::vector<log::Entry> lines = log::entries(clearedAt_, 600);
        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f;
        std::size_t shown = 0;
        const std::uint64_t focus = log::focus();
        if (focus) ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.35f, 1.0f), "focus: entity %llu only (log focus off)", static_cast<unsigned long long>(focus));
        for (const log::Entry& e : lines) {
            if (focus && e.entity != focus) continue;
            if (static_cast<int>(e.level) < minLevel_ || !log::passes(log::Output::Console, e.level, e.category)) continue;
            if (textFilter_[0] && log::format(e).find(textFilter_) == std::string::npos) continue;
            drawEntry(e);
            ++shown;
        }
        if ((atBottom && shown != lastLineCount_) || focusInput_) ImGui::SetScrollHereY(1.0f);
        lastLineCount_ = shown;
        ImGui::EndChild();
        ImGui::SameLine();

        // Every command, filterable (click to put it on the input line, hover for its help); with
        // Ctrl+R, the history matching the input instead, newest first.
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_R)) searching_ = !searching_, focusInput_ = true;
        ImGui::BeginChild("##commands", ImVec2(listWidth, -inputHeight), ImGuiChildFlags_Borders);
        if (searching_) {
            ImGui::TextDisabled("history (Ctrl+R: commands)");
            for (auto it = history_.rbegin(); it != history_.rend(); ++it) {
                if (input_[0] && it->find(input_) == std::string::npos) continue;
                ImGui::PushID(static_cast<int>(it - history_.rbegin()));
                if (ImGui::Selectable(it->c_str())) {
                    std::snprintf(input_, sizeof(input_), "%s", it->c_str());
                    searching_ = false, focusInput_ = true;
                }
                ImGui::PopID();
            }
        } else {
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##filter", "filter commands", filter_, sizeof(filter_));
            for (const auto& [name, help] : console().commandList()) {
                if (filter_[0] && name.find(filter_) == std::string::npos && help.find(filter_) == std::string::npos) continue;
                if (ImGui::Selectable(name.c_str())) {
                    std::snprintf(input_, sizeof(input_), "%s ", name.c_str());
                    focusInput_ = true;
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", help.c_str());
            }
        }
        ImGui::EndChild();

        // Input line.
        ImGui::SetNextItemWidth(-1);
        if (focusInput_) {
            ImGui::SetKeyboardFocusHere();
            focusInput_ = false;
        }
        const ImGuiInputTextFlags inputFlags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory |
                                               ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackCharFilter;
        if (ImGui::InputTextWithHint("##input", "command (Tab completes, Up/Down history, Ctrl+R searches it, ` closes)", input_,
                                     sizeof(input_), inputFlags, &ConsoleView::inputCallback, this)) {
            submit(input_);
            input_[0] = '\0';
            searching_ = false;
            focusInput_ = true;
        }
    }
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar();
}

} // namespace dangine
