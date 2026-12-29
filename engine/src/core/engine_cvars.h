#pragma once
// The engine's own cvars, registered in one place (docs/COMMANDS.md lists them all).
#include <dangine/cvar.h>

#include <cstdint>

namespace dangine {

struct EngineCVars {
    // The frame and the window.
    CVar* width;
    CVar* height;
    CVar* fit;
    CVar* integerScale;
    CVar* uiScale;
    CVar* vsync;
    CVar* fullscreen;
    // The picture.
    CVar* wireframe;
    CVar* smoothProbe;
    CVar* lightBands;
    CVar* brightness;
    CVar* contrast;
    CVar* aniso;
    CVar* lodBias;
    CVar* mipmaps;
    CVar* showFps;
    // Dev tools.
    CVar* overlay;
    CVar* conPause;
    CVar* mcpEnable;
    CVar* mcpPort;
    CVar* controlTimeout;
    CVar* perfMinFps;
    CVar* perfInterval;
};

// Registers them all (and the engine cvars read elsewhere by name: r_fov, in_mouse_sens, the console's
// look...). Before the command line is read, so "+r_wireframe 1" applies at once.
EngineCVars registerEngineCVars();

// Whether a cvar changed since the last look (its modificationCount): the loop applies a changed
// renderer setting once, not every frame.
class CVarChange {
public:
    explicit CVarChange(const CVar* cvar) : cvar_(cvar), seen_(cvar->modificationCount) {}
    bool changed() {
        if (cvar_->modificationCount == seen_) return false;
        seen_ = cvar_->modificationCount;
        return true;
    }

private:
    const CVar* cvar_;
    std::uint64_t seen_;
};

} // namespace dangine
