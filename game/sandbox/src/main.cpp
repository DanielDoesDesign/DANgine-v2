// Sandbox game: flies a noclip camera through a grid-map test room.
#include <dangine/dangine.h>

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <format>

namespace {

class Sandbox final : public dangine::App {
public:
    bool onInit(dangine::Renderer& renderer) override {
        using namespace dangine;
        testPattern_ = cvars().add("sb_test_pattern", "0", "sandbox: show the diagnostic pattern instead of the room");
        mouseSensitivity_ = cvars().add("sb_mouse_sens", "0.0025", "sandbox: radians per mouse pixel");
        moveSpeed_ = cvars().add("sb_move_speed", "4.0", "sandbox: units per second (Shift x3)");
        registerCommands();
        loadLevel(renderer);
        return true; // a failed level falls back to the test pattern
    }

    void onUpdate(float dt) override {
        using dangine::Key;
        dangine::Input& in = dangine::input();

        if (in.mouseCaptured()) {
            const glm::vec2 d = in.mouseDelta() * mouseSensitivity_->asFloat();
            camera_.yaw -= d.x;
            camera_.pitch = std::clamp(camera_.pitch - d.y, -1.55f, 1.55f);
        }

        glm::vec3 move(0.0f);
        const glm::vec3 fwd = camera_.forward();
        if (in.down(Key::W)) move += fwd;
        if (in.down(Key::S)) move -= fwd;
        if (in.down(Key::D)) move += camera_.right();
        if (in.down(Key::A)) move -= camera_.right();
        if (in.down(Key::Space)) move.y += 1.0f;
        if (in.down(Key::C)) move.y -= 1.0f;
        if (glm::dot(move, move) > 0.0f) {
            float speed = moveSpeed_->asFloat() * (in.down(Key::LShift) ? 3.0f : 1.0f);
            camera_.position += glm::normalize(move) * speed * dt;
        }
    }

    void onRender(dangine::FrameContext& frame) override {
        dangine::Renderer& r = frame.renderer;
        if (testPattern_->asBool() || !levelOk_) {
            r.clear({0.0f, 0.0f, 0.0f, 1.0f});
            r.drawTestPattern(static_cast<float>(frame.time));
            return;
        }
        r.clear({map_.fog.color, 1.0f});
        r.setCamera(camera_);
        r.setFog(map_.fog);
        r.setLightLevels(8);
        const glm::mat4 identity(1.0f);
        r.drawMesh(floorMesh_, floorTex_, identity);
        r.drawMesh(ceilingMesh_, ceilingTex_, identity);
        r.drawMesh(wallMesh_, wallTex_, identity);
    }

private:
    static constexpr float kEyeHeight = 1.6f;

    void loadLevel(dangine::Renderer& r) {
        using namespace dangine;
        std::string error;
        if (!loadGridMap("assets/maps/test_room.json", map_, error)) {
            log::error("sandbox: map load failed: {}", error);
            return;
        }
        GridMapMeshes meshes = buildGridMapMeshes(map_);
        wallMesh_ = r.createMesh(meshes.walls);
        floorMesh_ = r.createMesh(meshes.floor);
        ceilingMesh_ = r.createMesh(meshes.ceiling);
        wallTex_ = loadTexture(r, map_.wallTexture);
        floorTex_ = loadTexture(r, map_.floorTexture);
        ceilingTex_ = loadTexture(r, map_.ceilingTexture);
        respawn();
        levelOk_ = wallMesh_ && floorMesh_ && ceilingMesh_;
        log::info("sandbox: loaded '{}' ({}x{} tiles, {} wall / {} floor tris)", map_.name, map_.width(),
                  map_.height(), meshes.walls.indices.size() / 3, meshes.floor.indices.size() / 3);
    }

    void respawn() {
        camera_.position = map_.spawn + glm::vec3(0.0f, kEyeHeight, 0.0f);
        camera_.yaw = 0.0f;
        camera_.pitch = 0.0f;
    }

    void registerCommands() {
        using namespace dangine;
        Console& c = console();
        c.addCommand("cam_info", "print camera position and angles (degrees)",
                     [this](const Console::Args&, std::string& out) {
                         out += std::format("pos {:.2f} {:.2f} {:.2f}  yaw {:.1f}  pitch {:.1f}\n",
                                            camera_.position.x, camera_.position.y, camera_.position.z,
                                            glm::degrees(camera_.yaw), glm::degrees(camera_.pitch));
                     });
        c.addCommand("cam_pos", "cam_pos x y z: move the camera", [this](const Console::Args& a, std::string& out) {
            if (a.size() < 4) {
                out += "usage: cam_pos x y z\n";
                return;
            }
            camera_.position = {std::stof(a[1]), std::stof(a[2]), std::stof(a[3])};
            out += "ok\n";
        });
        c.addCommand("cam_look", "cam_look yaw pitch (degrees; yaw 0 = -Z, 90 = -X)",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 3) {
                             out += "usage: cam_look yaw pitch\n";
                             return;
                         }
                         camera_.yaw = glm::radians(std::stof(a[1]));
                         camera_.pitch = std::clamp(glm::radians(std::stof(a[2])), -1.55f, 1.55f);
                         out += "ok\n";
                     });
        c.addCommand("respawn", "return the camera to the map spawn", [this](const Console::Args&, std::string& out) {
            respawn();
            out += "ok\n";
        });
    }

    dangine::Camera camera_;
    dangine::GridMap map_;
    dangine::CVar* testPattern_ = nullptr;
    dangine::CVar* mouseSensitivity_ = nullptr;
    dangine::CVar* moveSpeed_ = nullptr;
    bool levelOk_ = false;
    dangine::MeshHandle wallMesh_ = 0, floorMesh_ = 0, ceilingMesh_ = 0;
    dangine::TextureHandle wallTex_ = 0, floorTex_ = 0, ceilingTex_ = 0;
};

} // namespace

int main(int argc, char** argv) {
    Sandbox app;
    dangine::AppConfig config;
    config.title = "DANgine Sandbox";
    return dangine::run(app, config, argc, argv);
}
