#include "ui/console_view.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/log.h>

#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <sstream>

namespace dangine {

ConsoleView& consoleView() {
    static ConsoleView view;
    return view;
}

namespace {

std::vector<std::string> completions(std::string_view prefix) {
    std::vector<std::string> out;
    for (const auto& [name, help] : console().commandList()) {
        if (name.starts_with(prefix)) out.push_back(name);
    }
    for (const CVar* v : cvars().list()) {
        if (v->name.starts_with(prefix)) out.push_back(v->name);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

ImVec4 lineColor(const std::string& line) {
    if (line.find(" ERROR ") != std::string::npos) return {1.0f, 0.45f, 0.4f, 1.0f};
    if (line.find(" WARN ") != std::string::npos) return {1.0f, 0.8f, 0.4f, 1.0f};
    if (line.find(" INFO  > ") != std::string::npos) return {0.95f, 0.75f, 0.35f, 1.0f}; // what you typed
    return {0.82f, 0.82f, 0.78f, 1.0f};
}

} // namespace

void ConsoleView::submit(const std::string& line) {
    if (line.empty()) return;
    log::info("> {}", line);
    std::stringstream out(console().exec(line));
    for (std::string l; std::getline(out, l);) log::info("  {}", l);
    if (history_.empty() || history_.back() != line) history_.push_back(line);
    historyPos_ = -1;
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
        if (text.find(' ') != std::string::npos) return 0; // complete the first word only
        const std::vector<std::string> found = completions(text);
        if (found.size() == 1) {
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, (found[0] + " ").c_str());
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
            for (const std::string& f : found) all += f + "  ";
            log::info("  {}", all);
        }
    }
    return 0;
}

void ConsoleView::draw(float dt) {
    slide_ = std::clamp(slide_ + (open_ ? dt : -dt) * 6.0f, 0.0f, 1.0f);
    if (slide_ <= 0.0f) return;
    const ImGuiIO& io = ImGui::GetIO();
    const float eased = 1.0f - (1.0f - slide_) * (1.0f - slide_);
    const float height = std::floor(io.DisplaySize.y * 0.5f * eased);
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, height));
    ImGui::SetNextWindowBgAlpha(0.92f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    const CVar* fontSize = cvars().find("con_font_size");
    ImGui::PushFont(nullptr, std::clamp(fontSize ? fontSize->asFloat() : 20.0f, 8.0f, 64.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoFocusOnAppearing;
    if (ImGui::Begin("##console", nullptr, flags)) {
        const float listWidth = std::min(300.0f, io.DisplaySize.x * 0.3f);
        const float inputHeight = ImGui::GetFrameHeightWithSpacing();

        // Scrollback: the engine log (command echoes and output are logged too).
        ImGui::BeginChild("##log", ImVec2(-listWidth - 8.0f, -inputHeight), ImGuiChildFlags_None);
        const std::vector<std::string> lines = log::tail(400);
        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f;
        for (const std::string& l : lines) {
            ImGui::PushStyleColor(ImGuiCol_Text, lineColor(l));
            ImGui::TextUnformatted(l.c_str());
            ImGui::PopStyleColor();
        }
        if ((atBottom && lines.size() != lastLineCount_) || focusInput_) ImGui::SetScrollHereY(1.0f);
        lastLineCount_ = lines.size();
        ImGui::EndChild();
        ImGui::SameLine();

        // Every command, filterable; click to put it on the input line, hover for its help.
        ImGui::BeginChild("##commands", ImVec2(listWidth, -inputHeight), ImGuiChildFlags_Borders);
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
        ImGui::EndChild();

        // Input line.
        ImGui::SetNextItemWidth(-1);
        if (focusInput_) {
            ImGui::SetKeyboardFocusHere();
            focusInput_ = false;
        }
        const ImGuiInputTextFlags inputFlags = ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory |
                                               ImGuiInputTextFlags_CallbackCompletion | ImGuiInputTextFlags_CallbackCharFilter;
        if (ImGui::InputTextWithHint("##input", "command (Tab completes, Up/Down history, ` closes)", input_, sizeof(input_),
                                     inputFlags, &ConsoleView::inputCallback, this)) {
            submit(input_);
            input_[0] = '\0';
            focusInput_ = true;
        }
    }
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar();
}

} // namespace dangine
