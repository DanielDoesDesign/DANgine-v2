#pragma once
// Level editor, in game: the edit key (F4, Settings > Controls) flies the camera through the level
// with the game paused. The level file's JSON is the document: every edit changes it and the level
// is rebuilt from it in memory (entities move on screen at once; the rebuild follows when the edits
// pause). Ctrl+S writes it back to assets/maps (the source tree and the copy next to the game).
//
// Tools (keys 1-6 while flying, or the panel): Select (click an entity; arrows nudge, R rotates,
// Delete, Ctrl+D duplicates), Place (click to drop the chosen prefab; wheel picks), Wall / Floor
// (click to paint grid tiles in dungeons), Raise / Lower (outdoor terrain). Ctrl+Z / Ctrl+Y undo.
#include "game_context.h"

#include <dangine/dangine.h>
#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <vector>

class Editor {
public:
    enum class Tool { Select, Place, Wall, Floor, Raise, Lower };

    explicit Editor(GameContext& ctx) : ctx_(ctx) {}

    bool active() const { return active_; }
    // Starts editing the current level (false, with a reason in `why`, if it cannot be edited).
    bool begin(std::string& why);
    void end();

    void update(const dangine::Input& in, float dt);
    void draw(dangine::Renderer& r) const; // selection marker, tool and hints (UI pixels)
    void imgui();                          // the tool panel (window pixels)

    // The edits (keys, clicks, panel and console commands all come here).
    void setTool(Tool t) { tool_ = t; }
    Tool tool() const { return tool_; }
    bool select(int index); // an entry of the document's "entities" (-1: none)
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

private:
    void edit();   // record the document before a change (undo) and mark the rebuild
    void reload(); // rebuild the level from the document, keeping the camera
    dangine::Entity entityFor(int index) const;
    nlohmann::json* entry(int index);
    glm::vec2 entryPos(const nlohmann::json& e) const;
    std::string prefabName() const;

    GameContext& ctx_;
    bool active_ = false;
    bool wasNoclip_ = false;
    Tool tool_ = Tool::Select;
    nlohmann::json doc_;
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
};
