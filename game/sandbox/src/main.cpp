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
        flySpeed_ = cvars().add("sb_fly_speed", "6.0", "sandbox: noclip units per second (Shift x3)");
        noclip_ = cvars().add("sb_noclip", "0", "sandbox: fly through walls (N toggles)");
        registerCommands();
        loadLevel(renderer);
        return true; // a failed level falls back to the test pattern
    }

    void onUpdate(float dt) override {
        using dangine::Key;
        dangine::Input& in = dangine::input();

        // Mouse delta is only non-zero while captured (or injected by devtools).
        const glm::vec2 look = in.mouseDelta() * mouseSensitivity_->asFloat();
        camera_.yaw -= look.x;
        camera_.pitch = std::clamp(camera_.pitch - look.y, -1.55f, 1.55f);

        if (in.pressed(Key::N)) {
            setNoclip(!noclip_->asBool());
        }
        const glm::vec2 axes((in.down(Key::D) ? 1.0f : 0.0f) - (in.down(Key::A) ? 1.0f : 0.0f),
                             (in.down(Key::W) ? 1.0f : 0.0f) - (in.down(Key::S) ? 1.0f : 0.0f));

        if (noclip_->asBool()) {
            glm::vec3 move = camera_.forward() * axes.y + camera_.right() * axes.x;
            if (in.down(Key::Space)) move.y += 1.0f;
            if (in.down(Key::C)) move.y -= 1.0f;
            if (glm::dot(move, move) > 0.0f) {
                const float speed = flySpeed_->asFloat() * (in.down(Key::LShift) ? 3.0f : 1.0f);
                camera_.position += glm::normalize(move) * speed * dt;
            }
            return;
        }

        dangine::PlayerInput pin;
        pin.move = axes;
        pin.yaw = camera_.yaw;
        pin.jump = in.down(Key::Space);
        pin.run = in.down(Key::LShift);
        player_.update(world_, pin, dt, moveSettings_);
        camera_.position = player_.eye(moveSettings_);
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
    void loadLevel(dangine::Renderer& r) {
        using namespace dangine;
        std::string error;
        if (!loadGridMap("assets/maps/test_room.json", map_, error)) {
            log::error("sandbox: map load failed: {}", error);
            return;
        }
        GridMapMeshes meshes = buildGridMapMeshes(map_);
        world_.clear();
        addGridMapColliders(world_, map_);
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
        player_ = {};
        player_.position = map_.spawn;
        camera_.position = player_.eye(moveSettings_);
        camera_.yaw = 0.0f;
        camera_.pitch = 0.0f;
    }

    void setNoclip(bool on) {
        dangine::cvars().set("sb_noclip", on ? "1" : "0");
        if (!on) { // drop back into the world where the camera is
            player_.position = camera_.position - glm::vec3(0.0f, moveSettings_.eyeHeight, 0.0f);
            player_.velocity = glm::vec3(0.0f);
        }
        dangine::log::info("noclip {}", on ? "on" : "off");
    }

    void registerCommands() {
        using namespace dangine;
        Console& c = console();
        c.addCommand("cam_info", "print camera/player state (angles in degrees)",
                     [this](const Console::Args&, std::string& out) {
                         out += std::format("eye {:.2f} {:.2f} {:.2f}  yaw {:.1f}  pitch {:.1f}  noclip {}\n",
                                            camera_.position.x, camera_.position.y, camera_.position.z,
                                            glm::degrees(camera_.yaw), glm::degrees(camera_.pitch),
                                            noclip_->asBool() ? 1 : 0);
                         out += std::format("feet {:.2f} {:.2f} {:.2f}  vel {:.2f} {:.2f} {:.2f}  onGround {}\n",
                                            player_.position.x, player_.position.y, player_.position.z,
                                            player_.velocity.x, player_.velocity.y, player_.velocity.z,
                                            player_.onGround ? 1 : 0);
                     });
        c.addCommand("noclip", "toggle flying through walls (N)", [this](const Console::Args&, std::string& out) {
            setNoclip(!noclip_->asBool());
            out += noclip_->asBool() ? "noclip on\n" : "noclip off\n";
        });
        c.addCommand("cam_pos", "cam_pos x y z: move the camera", [this](const Console::Args& a, std::string& out) {
            if (a.size() < 4) {
                out += "usage: cam_pos x y z\n";
                return;
            }
            camera_.position = {std::stof(a[1]), std::stof(a[2]), std::stof(a[3])};
            player_.position = camera_.position - glm::vec3(0.0f, moveSettings_.eyeHeight, 0.0f);
            player_.velocity = glm::vec3(0.0f);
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
    dangine::CVar* flySpeed_ = nullptr;
    dangine::CVar* noclip_ = nullptr;
    dangine::CollisionWorld world_;
    dangine::PlayerController player_;
    dangine::PlayerMoveSettings moveSettings_;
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
