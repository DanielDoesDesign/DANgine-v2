#pragma once
// The drop-down console (` key), after LimboConsole (the Squadfare source's console): the game's
// name in boxed letters, the engine log filtered by level and text above, an input line with
// history (Up/Down, kept between runs; Ctrl+R searches it) and Tab completion (commands, cvars,
// then history), and a clickable list of every command on the right (docs/engine/log.md).

struct ImGuiInputTextCallbackData;

#include <cstdint>
#include <string>
#include <vector>

namespace dangine {

class ConsoleView {
public:
    // At start, after the app's commands exist: the greeting's title, and with `persist` the saved
    // history and autoexec.cfg (made empty when missing), both in the executable's folder.
    void start(const std::string& title, bool persist);
    void toggle() { open_ = !open_; focusInput_ = open_; }
    void close() { open_ = false; }
    bool open() const { return open_; }
    void clear();        // the lines so far leave the window (not the log)
    void eraseHistory(); // and its file
    // Between ImGui::NewFrame and ImGui::Render. Slides in and out over a few frames.
    void draw(float dt);

private:
    void submit(const std::string& line);
    void saveHistory() const;
    static int inputCallback(::ImGuiInputTextCallbackData* data);

    bool open_ = false;
    bool focusInput_ = false;
    bool persist_ = false;
    bool searching_ = false; // Ctrl+R: the right column lists the history matching the input
    float slide_ = 0.0f;     // 0 hidden .. 1 fully down
    char input_[512] = {};
    char filter_[64] = {};
    char textFilter_[64] = {};
    int minLevel_ = 0; // log::Level shown and above
    std::string title_;
    std::uint64_t clearedAt_ = 0; // log seq: lines up to it are not shown
    std::vector<std::string> history_;
    int historyPos_ = -1; // -1: editing a new line
    std::size_t lastLineCount_ = 0;
};

ConsoleView& consoleView();

} // namespace dangine
