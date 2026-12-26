// The dangine_sprites8 module: direction picking (entity facing x camera direction, the 6-direction
// fallback), sheet parsing, frame picking by action, and the system writing the SpriteVisual.
#include <dangine/components.h>
#include <dangine/sprites8/sprites8.h>

#include <doctest/doctest.h>

#include <glm/trigonometric.hpp>
#include <nlohmann/json.hpp>

using namespace dangine;
using namespace dangine::sprites8;

namespace {

float deg(float d) { return glm::radians(d); }

// A sheet laid out as tools/sprites makes the placeholder: 48 x 64 cells, 8 frames; idle, walk and
// death in six directions, run in eight.
nlohmann::json sheetJson() {
    nlohmann::json doc = {{"image", "x.png"}, {"cell", {48, 64}}, {"pivot", {24, 44}}, {"pixelsPerMetre", 64}};
    const char* six[] = {"down", "down_left", "down_right", "up", "up_left", "up_right"};
    const char* eight[] = {"down", "down_left", "down_right", "up", "up_left", "up_right", "left", "right"};
    int row = 0;
    const auto action = [&](const char* name, float fps, bool loop, auto& dirs) {
        nlohmann::json clips = nlohmann::json::object();
        for (const char* d : dirs) clips[d] = {{"row", row++}, {"frames", 8}};
        doc["actions"][name] = {{"fps", fps}, {"loop", loop}, {"clips", clips}};
    };
    action("idle", 5.0f, true, six);
    action("walk", 10.0f, true, six);
    action("run", 10.0f, true, eight);
    action("death", 5.0f, false, six);
    return doc;
}

Sheet sheet() {
    Sheet s;
    std::string error;
    REQUIRE(parseSheet(sheetJson(), 384, 26 * 64, s, &error));
    return s;
}

} // namespace

TEST_CASE("sprites8: direction names, both spellings") {
    CHECK(std::string(dirName(Dir::DownLeft)) == "down_left");
    CHECK(dirFromName("down_left") == Dir::DownLeft);
    CHECK(dirFromName("left_down") == Dir::DownLeft);
    CHECK(dirFromName("Right_Up") == Dir::UpRight);
    CHECK_FALSE(dirFromName("sideways").has_value());
}

TEST_CASE("sprites8: the camera's 0..7 as a yaw (0 north, clockwise)") {
    CHECK(cameraYawFromDir(0) == doctest::Approx(0.0f));
    CHECK(cameraYawFromDir(2) == doctest::Approx(deg(-90.0f))); // east: + turns left, so clockwise is negative
    CHECK(cameraYawFromDir(4) == doctest::Approx(deg(-180.0f)));
    CHECK(cameraYawFromDir(9) == doctest::Approx(cameraYawFromDir(1)));
}

TEST_CASE("sprites8: eight directions from the entity's facing and the camera's") {
    // Camera looking north. An entity facing north shows its back; facing south, its front.
    CHECK(pickDir8(deg(0), 0) == Dir::Up);
    CHECK(pickDir8(deg(180), 0) == Dir::Down);
    CHECK(pickDir8(deg(90), 0) == Dir::Left);   // faces west: to the camera's left
    CHECK(pickDir8(deg(-90), 0) == Dir::Right); // faces east
    CHECK(pickDir8(deg(45), 0) == Dir::UpLeft);
    CHECK(pickDir8(deg(135), 0) == Dir::DownLeft);
    CHECK(pickDir8(deg(-135), 0) == Dir::DownRight);
    CHECK(pickDir8(deg(-45), 0) == Dir::UpRight);
    CHECK(pickDir8(deg(20), 0) == Dir::Up);      // within 22.5 degrees
    CHECK(pickDir8(deg(25), 0) == Dir::UpLeft);

    // Turning the camera turns the view: an entity facing south seen by cameras round the compass.
    const float south = deg(180);
    CHECK(pickDir8(south, cameraYawFromDir(0)) == Dir::Down);
    CHECK(pickDir8(south, cameraYawFromDir(1)) == Dir::DownRight); // camera north-east
    CHECK(pickDir8(south, cameraYawFromDir(2)) == Dir::Right);     // camera east: the entity faces its right
    CHECK(pickDir8(south, cameraYawFromDir(4)) == Dir::Up);        // camera south: its back
    CHECK(pickDir8(south, cameraYawFromDir(6)) == Dir::Left);
    // Every facing x every camera direction: the same relative turn gives the same direction.
    for (int c = 0; c < 8; ++c)
        for (int f = 0; f < 8; ++f) {
            const float cam = cameraYawFromDir(c), face = cam + deg(45.0f * static_cast<float>(f));
            CHECK(pickDir8(face, cam) == static_cast<Dir>((8 - f) % 8));
        }
}

TEST_CASE("sprites8: six-direction sheets show a diagonal for a side view") {
    // Dead side-on: the diagonal facing the camera, when nothing was shown before.
    CHECK(pickDir(deg(90), 0, kSixDirs, Dir::Down) == Dir::DownLeft);
    CHECK(pickDir(deg(-90), 0, kSixDirs, Dir::Down) == Dir::DownRight);
    // Leaning: the diagonal the angle leans to.
    CHECK(pickDir(deg(80), 0, kSixDirs, Dir::Down) == Dir::UpLeft);
    CHECK(pickDir(deg(100), 0, kSixDirs, Dir::Down) == Dir::DownLeft);
    CHECK(pickDir(deg(-80), 0, kSixDirs, Dir::Down) == Dir::UpRight);
    CHECK(pickDir(deg(-100), 0, kSixDirs, Dir::Down) == Dir::DownRight);
    // A neighbour shown before stays (no flicker turning through the side).
    CHECK(pickDir(deg(100), 0, kSixDirs, Dir::UpLeft) == Dir::UpLeft);
    CHECK(pickDir(deg(80), 0, kSixDirs, Dir::DownLeft) == Dir::DownLeft);
    // Directions the sheet has are never replaced.
    CHECK(pickDir(deg(45), 0, kSixDirs, Dir::Down) == Dir::UpLeft);
    CHECK(pickDir(deg(90), 0, kAllDirs, Dir::Down) == Dir::Left);
    // The camera's turn counts the same way: facing south, camera east (side view) -> DownRight.
    CHECK(pickDir(deg(180), cameraYawFromDir(2), kSixDirs, Dir::Down) == Dir::DownRight);
    // A sheet with only Down shows Down whatever the facing.
    CHECK(pickDir(deg(0), 0, dirBit(Dir::Down), Dir::Up) == Dir::Down);
}

TEST_CASE("sprites8: parsing a sheet") {
    const Sheet s = sheet();
    CHECK(s.actions.size() == 4);
    REQUIRE(s.find("run"));
    CHECK(s.find("run")->available() == kAllDirs);
    CHECK(s.find("idle")->available() == kSixDirs);
    CHECK_FALSE(s.find("death")->loop);
    CHECK(s.size().x == doctest::Approx(0.75f));
    CHECK(s.size().y == doctest::Approx(1.0f));
    CHECK(s.lift() == doctest::Approx(-20.0f / 64.0f)); // feet 20 px above the cell's bottom
    const glm::vec4 uv = s.uv(2, 3);
    CHECK(uv.x == doctest::Approx(3.0f * 48.0f / 384.0f));
    CHECK(uv.y == doctest::Approx(2.0f * 64.0f / (26.0f * 64.0f)));

    Sheet bad;
    std::string error;
    CHECK_FALSE(parseSheet(sheetJson(), 384, 10 * 64, bad, &error)); // rows past the atlas
    CHECK(error.find("outside") != std::string::npos);
    nlohmann::json broken = sheetJson();
    broken["actions"]["idle"]["clips"]["sideways"] = {{"row", 0}, {"frames", 1}};
    CHECK_FALSE(parseSheet(broken, 384, 26 * 64, bad, &error));
}

TEST_CASE("sprites8: frames by action and time; one-shots hold the last frame") {
    const Sheet s = sheet();
    // Walk at 10 fps: 0.25 s in is frame 2, 0.85 s wraps to frame 0 of 8... (8.5 -> 0).
    Pick p = pickFrame(s, "walk", 0.25f, deg(180), 0, Dir::Down);
    CHECK(p.action->name == "walk");
    CHECK(p.dir == Dir::Down);
    CHECK(p.row == s.find("walk")->clips[static_cast<int>(Dir::Down)].row);
    CHECK(p.frame == 2);
    CHECK(pickFrame(s, "walk", 0.85f, deg(180), 0, Dir::Down).frame == 0);
    // Death at 5 fps, 8 frames: holds 7 from 1.4 s on.
    p = pickFrame(s, "death", 0.5f, deg(180), 0, Dir::Down);
    CHECK(p.frame == 2);
    CHECK_FALSE(p.finished);
    p = pickFrame(s, "death", 3.0f, deg(180), 0, Dir::Down);
    CHECK(p.frame == 7);
    CHECK(p.finished);
    // Unknown actions play idle. Run has true sides, walk falls back to a diagonal.
    CHECK(pickFrame(s, "dance", 0.0f, 0, 0, Dir::Down).action->name == "idle");
    CHECK(pickFrame(s, "run", 0.0f, deg(90), 0, Dir::Down).dir == Dir::Left);
    CHECK(pickFrame(s, "walk", 0.0f, deg(90), 0, Dir::Down).dir == Dir::DownLeft);
}

TEST_CASE("sprites8: the system turns the sprite with the camera and fills the SpriteVisual") {
    const Sheet body = sheet();
    Scene scene;
    const EntityId e = scene.registry.create();
    scene.registry.add<Transform>(e);
    scene.registry.add<Sprite8>(e, {.sheet = &body, .overlay = &body, .facingYaw = deg(180)});
    sprites8System(scene, 0.0f, cameraYawFromDir(0));
    const Sprite8& s = *scene.registry.get<Sprite8>(e);
    const SpriteVisual* v = scene.registry.get<SpriteVisual>(e);
    REQUIRE(v);
    CHECK(v->facing == SpriteFacing::Camera); // added camera-facing
    CHECK(s.dir == Dir::Down);
    CHECK(v->uvRect == body.uv(s.row, 0));
    CHECK(v->size.y == doctest::Approx(1.0f));
    CHECK(v->overlayUv == v->uvRect); // the second layer follows the same cell
    const int downRow = s.row;

    sprites8System(scene, 1.0f / 60.0f, cameraYawFromDir(4)); // the camera swings round to the south
    CHECK(s.dir == Dir::Up);
    CHECK(s.row != downRow);

    // A new action restarts its clock.
    scene.registry.get<Sprite8>(e)->action = "death";
    sprites8System(scene, 0.5f, cameraYawFromDir(4));
    CHECK(s.playing == "death");
    CHECK(s.frame == 0);
    sprites8System(scene, 0.5f, cameraYawFromDir(4));
    CHECK(s.frame == 2);
}
