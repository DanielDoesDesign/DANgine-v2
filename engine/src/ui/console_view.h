#pragma once
// The drop-down console (` key): engine log and command output above, an input line with
// history (Up/Down) and Tab completion below, and a clickable list of every command on the right.

struct ImGuiInputTextCallbackData;

#include <string>
#include <vector>

namespace dangine {

class ConsoleView {
public:
    void toggle() { open_ = !open_; focusInput_ = open_; }
    void close() { open_ = false; }
    bool open() const { return open_; }
    // Between ImGui::NewFrame and ImGui::Render. Slides in and out over a few frames.
    void draw(float dt);

private:
    void submit(const std::string& line);
    static int inputCallback(::ImGuiInputTextCallbackData* data);

    bool open_ = false;
    bool focusInput_ = false;
    float slide_ = 0.0f; // 0 hidden .. 1 fully down
    char input_[512] = {};
    char filter_[64] = {};
    std::vector<std::string> history_;
    int historyPos_ = -1; // -1: editing a new line
    std::size_t lastLineCount_ = 0;
};

ConsoleView& consoleView();

} // namespace dangine
