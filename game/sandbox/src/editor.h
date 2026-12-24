#pragma once
// Level editor, in game: the edit key (F4, Settings > Controls) flies the camera through the level
// with the game paused. The level file's JSON is the document: every edit changes it and the level
// is rebuilt from it in memory (entities move on screen at once; the rebuild follows when the edits
// pause). Ctrl+S writes it back to assets/maps (the source tree and the copy next to the game).
//
// Tools (keys 1-6 while flying, or the panel): Select (click an entity; arrows nudge, R rotates,
// Delete, Ctrl+D duplicates), Place (click to drop the chosen prefab; wheel picks), Wall / Floor
// (click to paint grid tiles in dungeons), Raise / Lower (outdoor terrain), Block (blockout boxes
// and ramps; PgUp / PgDn lift the selected block). Ctrl+Z / Ctrl+Y undo.
//
// Views: V switches between the one 3D view and four panels (top, front and side wireframe plus
// 3D). With the cursor free (Esc), clicks act where the cursor points in any panel, the right
// button held looks around, dragging the selection in a flat panel moves it (the arrows on it in
// the 3D panel move it along one axis), the wheel zooms the flat panels and F centres them on the
// selection.
#include "game_context.h"

#include <dangine/dangine.h>
#include <nlohmann/json.hpp>

#include <optional>
#include <utility>
#include <string>
#include <vector>

class Editor {
public:
    enum class Tool { Select, Place, Wall, Floor, Raise, Lower, Block };

    explicit Editor(GameContext& ctx) : ctx_(ctx) {}

    bool active() const { return active_; }
    // Starts editing the current level (false, with a reason in `why`, if it cannot be edited).
    bool begin(std::string& why);
    void end();

    // A viewport of the frame and its camera (low-res target pixels, origin top-left).
    struct Panel {
        const char* name;
        int x, y, w, h;
        dangine::Camera camera;
    };
    std::vector<Panel> panels(int targetW, int targetH) const;
    bool quad() const { return quad_; }
    void setQuad(bool on) { quad_ = on; }

    void update(const dangine::Input& in, float dt);
    void draw(dangine::Renderer& r) const; // records the frame size (the editor draws in ImGui)
    void imgui();                          // windows and overlay lines (window pixels)
    // The level design tool (dangine-editor): menu bar, tool, outliner and property panels around
    // the views. Off: the in-game edit mode, one small window.
    void setStudio(bool on) { studio_ = on; }
    dangine::ScreenRect sceneArea() const; // where the views go (empty: the whole window)
    // Requests from the menus, taken by the game: open a level, play from the camera.
    std::string takeOpenLevel() { return std::exchange(openLevel_, std::string()); }
    bool takePlay() { return std::exchange(playRequested_, false); }

    // The edits (keys, clicks, panel and console commands all come here).
    void setTool(Tool t) { tool_ = t; }
    Tool tool() const { return tool_; }
    bool select(int index);      // an entry of the document's "entities" (-1: none)
    bool selectBlock(int index); // an entry of "blocks"
    bool blockSelected() const { return blockSel_ && selected_ >= 0; }
    int blockCount() const;
    void placeBlock(glm::vec3 base, float yawDeg); // the panel's shape and size
    void raise(float dy);                          // a block, up or down
    int selected() const { return selected_; }
    void nudge(glm::vec2 deltaXZ);
    void rotate(float degrees);
    void remove();
    void duplicate();
    bool place(const std::string& prefab, glm::vec2 xz, float yawDeg);
    bool paint(glm::ivec2 tile, bool wall);
    void sculpt(glm::vec2 xz, float height);
    void undo();
    void redo();
    // Writes the document to assets/maps/<name>.json (both trees); name "" = the current level.
    bool save(const std::string& name, std::string& message);
    bool dirty() const { return dirty_; }
    int entityCount() const;
    void flush(); // rebuild now if an edit is waiting

    // What the view ray hits: a floor or terrain point, or a grid wall (its tile).
    struct Hit {
        glm::vec3 point{0.0f};
        glm::ivec2 tile{-1};
        bool wall = false;
    };
    std::optional<Hit> castRay(const glm::vec3& origin, const glm::vec3& dir, float maxDist = 80.0f) const;
    int pickEntity(const glm::vec3& origin, const glm::vec3& dir) const; // document index, -1 none
    int pickBlock(const glm::vec3& origin, const glm::vec3& dir, float* distance = nullptr) const;

private:
    void overlay();      // selection, arrows, grid, labels: ImGui lines over the frame
    void toolsUi();
    void selectionUi();
    void outlinerUi();
    void saveAsPopup();
    std::string hoverText() const;
    void act(const glm::vec3& origin, const glm::vec3& dir, const Panel* flat, glm::vec3 flatPoint); // the tool, at a ray
    void cursor(const dangine::Input& in); // free-cursor clicks, drags and zoom
    glm::vec3 focus() const;               // the selection's position (else the camera's feet)
    void recentre();                       // the flat panels move to the selection
    void moveTo(glm::vec2 xz);             // dragging: one undo step per drag
    void setPos(glm::vec2 xz);             // the selection's document position, and on screen
    void edit(bool rebuild = true); // record the document before a change (undo), and mark the rebuild
    void changed();                 // after changing the selection: blocks rebuild now, entities soon
    nlohmann::ordered_json* item();         // the selected entity or block entry
    void reload(); // rebuild the level from the document, keeping the camera
    dangine::Entity entityFor(int index) const;
    nlohmann::ordered_json* entry(int index);
    glm::vec2 entryPos(const nlohmann::ordered_json& e) const;
    std::string prefabName() const;

    GameContext& ctx_;
    bool active_ = false;
    bool wasNoclip_ = false;
    Tool tool_ = Tool::Select;
    nlohmann::ordered_json doc_;
    std::string savedAs_;      // file name to save to ("" until chosen, for generated levels)
    std::vector<std::string> undo_, redo_;
    bool dirty_ = false;       // differs from the file on disk
    float rebuildIn_ = -1.0f;  // seconds until the pending rebuild (< 0: none)
    int selected_ = -1;
    int prefab_ = 0;           // index into prefabNames()
    float snap_ = 0.25f;       // metres, for nudges and placement
    float brush_ = 4.0f;       // terrain brush radius
    std::string status_;       // last message, shown in the corner
    char saveName_[64] = {};
    bool quad_ = false;
    bool studio_ = false;
    dangine::ScreenRect area_;
    char prefabFilter_[32] = {};
    char outlinerFilter_[32] = {};
    bool openSaveAs_ = false;
    bool playRequested_ = false;
    std::string openLevel_;
    bool blockSel_ = false;     // selected_ is an index into "blocks", not "entities"
    int shape_ = 0;             // Block tool: 0 box, 1 ramp
    glm::vec3 blockSize_{2.0f, 1.0f, 2.0f};
    float zoom_ = 24.0f;        // metres the flat panels show top to bottom
    mutable glm::vec2 uiToTarget_{1.0f}; // from the last draw: UI pixels -> target pixels
    mutable glm::ivec2 target_{0};
    bool looking_ = false;
    glm::vec3 centre_{0.0f};    // what the flat panels look at
    bool flatClick_ = false;    // handling a click in a flat panel (the view stays put)      // the right button captured the mouse to look around
    // A drag in progress: the panel, and where the cursor and the selection started.
    int dragPanel_ = -1;
    int dragAxis_ = -1;         // 3D panel arrows: 0 = X, 1 = Z
    glm::vec2 dragFrom_{0.0f}, dragStartPos_{0.0f};
    bool dragRecorded_ = false;
};
