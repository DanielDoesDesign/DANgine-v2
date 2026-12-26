#include <dangine/player.h>

#include <dangine/bindings.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>

namespace dangine {

namespace {
constexpr float kViewEase = 5.0f;          // 1/s: how quickly the autopilot view settles on its look point
constexpr float kViewMaxRate = 3.0f;       // rad/s cap on autopilot view turning
constexpr float kLookAhead = 2.5f;         // m along the path the autopilot view looks at
constexpr float kViewHoldRadius = 1.0f;    // stop turning the view this close to the final target
constexpr float kWaypointRadius = 0.45f;   // advance to the next waypoint inside this
constexpr float kArriveRadius = 0.15f;     // final target tolerance
constexpr float kArriveSpeed = 0.3f;       // ...and nearly stopped
constexpr float kBrakeDecel = 6.0f;        // planned deceleration for the final approach (m/s^2)
constexpr float kStuckWindow = 1.0f;       // seconds
constexpr float kStuckDistance = 0.1f;     // must move this far per window while moving
constexpr float kFlySpeed = 6.0f;
constexpr float kPitchLimit = 1.55f;
constexpr float kFacingSpeed = 0.2f;       // m/s: walking faster than this turns the body's facing

float wrapAngle(float a) {
    while (a > glm::pi<float>()) a -= glm::two_pi<float>();
    while (a < -glm::pi<float>()) a += glm::two_pi<float>();
    return a;
}

float horizontalDistance(const glm::vec3& a, const glm::vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
} // namespace

// ---- The body ----

const char* PlayerBody::statusName(GoalStatus s) {
    switch (s) {
    case GoalStatus::Idle: return "idle";
    case GoalStatus::Moving: return "moving";
    case GoalStatus::Arrived: return "arrived";
    case GoalStatus::Stuck: return "stuck";
    case GoalStatus::Unreachable: return "unreachable";
    case GoalStatus::Cancelled: return "cancelled";
    }
    return "?";
}

void PlayerBody::spawn(const GridMap& map, const CollisionWorld& world) {
    map_ = &map;
    world_ = &world;
    body_ = {};
    body_.position = map.spawn;
    facing_ = 0.0f;
    goalStatus_ = GoalStatus::Idle;
    waypoints_.clear();
    glide_.active = false;
}

void PlayerBody::update(float dt, const Drive& drive) {
    if (goalActive() && drive.move != glm::vec2(0.0f)) stop(GoalStatus::Cancelled); // the human takes over

    if (glide_.active) {
        glide_.t += dt;
        const float u = std::clamp(glide_.t / glide_.duration, 0.0f, 1.0f);
        body_.position = glm::mix(glide_.from, glide_.to, glide_.ease ? smoothstep01(u) : u);
        body_.velocity = glm::vec3(0.0f);
        if (u >= 1.0f) glide_.active = false;
        return;
    }

    if (noclip_) {
        const float cy = std::cos(drive.yaw), sy = std::sin(drive.yaw), cp = std::cos(drive.pitch);
        const glm::vec3 forward(-sy * cp, std::sin(drive.pitch), -cy * cp), right(cy, 0.0f, -sy);
        glm::vec3 move = forward * drive.move.y + right * drive.move.x;
        if (drive.jump) move.y += 1.0f;
        if (drive.down) move.y -= 1.0f;
        if (glm::dot(move, move) > 0.0f) {
            body_.position += glm::normalize(move) * kFlySpeed * (drive.run ? 3.0f : 1.0f) * dt;
        }
        return;
    }

    PlayerInput pin;
    if (goalActive()) {
        pin = autopilot(dt); // sets its own movement heading; a view eases separately
    } else if (drive.input) {
        pin = *drive.input; // the game's movement rules shaped it
    } else {
        pin.move = drive.move;
        pin.run = drive.run;
        pin.yaw = drive.yaw;
    }
    // A game's rules own the whole input, jumping too (its keys may mean something else); a requested
    // jump (MCP, scripts) still goes through.
    pin.jump = pin.jump || (!drive.input && drive.jump) || jumpRequested_;
    jumpRequested_ = false;
    if (const CVar* v = cvars().find("pl_max_slope")) settings_.maxSlope = v->asFloat();
    if (const CVar* v = cvars().find("pl_max_slope_terrain")) settings_.maxSlopeTerrain = v->asFloat();
    body_.update(*world_, pin, dt, settings_);
    airTime_ = body_.onGround ? 0.0f : airTime_ + dt;
    airMax_ = std::max(airMax_, airTime_);
    if (std::hypot(body_.velocity.x, body_.velocity.z) > kFacingSpeed) {
        facing_ = std::atan2(-body_.velocity.x, -body_.velocity.z);
    }
}

bool PlayerBody::lookAhead(glm::vec3& point) const {
    const glm::vec3 pos = body_.position;
    if (!goalActive() || waypoints_.empty() || horizontalDistance(pos, goalTarget_) < kViewHoldRadius) return false;
    // A point kLookAhead metres further along the remaining path.
    glm::vec3 from = pos;
    point = waypoints_.back();
    float budget = kLookAhead;
    for (std::size_t i = waypointIndex_; i < waypoints_.size(); ++i) {
        const float seg = horizontalDistance(from, waypoints_[i]);
        if (seg >= budget) {
            point = from + (waypoints_[i] - from) * (budget / seg);
            break;
        }
        budget -= seg;
        from = waypoints_[i];
    }
    return true;
}

bool PlayerBody::clearLine(const glm::vec3& a, const glm::vec3& b) const {
    const float margin = settings_.halfWidth + 0.05f;
    const float len = horizontalDistance(a, b);
    const int samples = std::max(1, static_cast<int>(std::ceil(len / 0.1f)));
    for (int i = 0; i <= samples; ++i) {
        const glm::vec3 p = glm::mix(a, b, static_cast<float>(i) / samples);
        for (const glm::vec2 c : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(-1, 1), glm::vec2(1, 1)}) {
            const glm::ivec2 t = gridTileAt(*map_, p + glm::vec3(c.x * margin, 0.0f, c.y * margin));
            if (t.y < 0 || t.y >= static_cast<int>(map_->rows.size()) || t.x < 0 ||
                t.x >= static_cast<int>(map_->rows[t.y].size()) || map_->rows[t.y][t.x] == '#') {
                return false;
            }
        }
    }
    return true;
}

PlayerInput PlayerBody::autopilot(float dt) {
    PlayerInput pin;
    const glm::vec3 pos = body_.position;
    const bool last = waypointIndex_ + 1 >= waypoints_.size();
    const glm::vec3 target = waypoints_[waypointIndex_];
    const float dist = horizontalDistance(pos, target);

    const float speed = std::hypot(body_.velocity.x, body_.velocity.z);
    if (last && dist < kArriveRadius && speed < kArriveSpeed) {
        stop(GoalStatus::Arrived);
        return pin;
    }
    // Cut corners: skip ahead to the furthest waypoint in a clear straight line.
    if (!last && (dist < kWaypointRadius || clearLine(pos, waypoints_[waypointIndex_ + 1]))) {
        ++waypointIndex_;
        return autopilot(dt);
    }

    // Move straight at the waypoint; a view follows on its own (Player::easeAutopilotView).
    pin.yaw = std::atan2(-(target.x - pos.x), -(target.z - pos.z));
    pin.move.y = 1.0f;
    pin.run = goalRun_;
    if (last) {
        // Arrive, don't overshoot: cap speed so we can stop in the remaining distance.
        const float maxSpeed = settings_.walkSpeed * (pin.run ? settings_.runMultiplier : 1.0f);
        const float allowed = std::sqrt(2.0f * kBrakeDecel * std::max(dist - kArriveRadius * 0.5f, 0.0f));
        pin.move.y *= std::clamp(allowed / maxSpeed, 0.0f, 1.0f);
    }

    stuckTimer_ += dt;
    if (stuckTimer_ >= kStuckWindow) {
        if (horizontalDistance(pos, stuckCheckPos_) < kStuckDistance) {
            stop(GoalStatus::Stuck);
            return {};
        }
        stuckTimer_ = 0.0f;
        stuckCheckPos_ = pos;
    }
    return pin;
}

bool PlayerBody::goTo(const glm::vec3& target, bool run, std::string& error) {
    if (!map_) {
        error = "no map loaded";
        return false;
    }
    if (noclip_) {
        error = "noclip is on; the autopilot walks with physics (player_noclip false)";
        return false;
    }
    const auto from = gridTileAt(*map_, body_.position);
    const auto to = gridTileAt(*map_, target);
    const auto tiles = findGridPath(*map_, from, to);
    if (tiles.empty()) {
        goalStatus_ = GoalStatus::Unreachable;
        error = "no path to that position (target tile must be open floor and connected)";
        return false;
    }
    waypoints_.clear();
    for (std::size_t i = 1; i + 1 < tiles.size(); ++i) {
        waypoints_.push_back(gridTileCenter(*map_, tiles[i]));
    }
    waypoints_.push_back({target.x, 0.0f, target.z});
    waypointIndex_ = 0;
    goalTarget_ = {target.x, 0.0f, target.z};
    goalRun_ = run;
    goalStatus_ = GoalStatus::Moving;
    stuckTimer_ = 0.0f;
    stuckCheckPos_ = body_.position;
    return true;
}

void PlayerBody::stop(GoalStatus why) {
    if (goalStatus_ == GoalStatus::Moving) goalStatus_ = why;
}

float PlayerBody::goalDistance() const {
    return goalStatus_ == GoalStatus::Idle ? 0.0f : horizontalDistance(body_.position, goalTarget_);
}

void PlayerBody::glideTo(const glm::vec3& feet, float duration, bool ease) {
    stop(GoalStatus::Cancelled);
    glide_ = {body_.position, feet, 0.0f, duration, ease, true};
}

void PlayerBody::place(const glm::vec3& feet) {
    glide_.active = false;
    body_.position = feet;
    body_.velocity = glm::vec3(0.0f);
}

void PlayerBody::teleport(const glm::vec3& feet) {
    glide_.active = false;
    body_.position = feet;
    // Feet given at floor height may be inside a ramp or block there: stand on its surface instead
    // (a box starting inside a brush is not stopped by it).
    RayHit hit;
    constexpr float kLook = 1.5f; // from this far above the feet, under a grid ceiling
    if (world_ && world_->raycast(feet + glm::vec3(0.0f, kLook, 0.0f), {0.0f, -1.0f, 0.0f}, kLook, hit)) {
        body_.position.y = std::max(feet.y, hit.point.y);
    }
    body_.velocity = glm::vec3(0.0f);
    body_.onGround = false;
    airTime_ = airMax_ = 0.0f;
    stop(GoalStatus::Cancelled);
}

void PlayerBody::setNoclip(bool on) {
    if (on == noclip_) return;
    noclip_ = on;
    stop(GoalStatus::Cancelled);
    if (!on) teleport(body_.position);
    log::info("noclip {}", on ? "on" : "off");
}

// ---- The first-person view over the body ----

void Player::spawn(const GridMap& map, const CollisionWorld& world) {
    body_ = &ownBody_; // a level load ends any possession (the agent went with the old level)
    held_ = nullptr;
    body_->spawn(map, world);
    camera_.yaw = 0.0f;
    camera_.pitch = 0.0f;
    syncCamera();
}

void Player::applyFov() {
    if (const CVar* fov = cvars().find("r_fov")) camera_.fovY = glm::radians(fov->asFloat());
}

void Player::idleTurn(float radians) {
    camera_.yaw += radians;
    applyFov();
}

glm::vec2 Player::moveKeys(Input& in) const {
    const auto key = [&](Act a) { return moveKeys_ && held(in, a); };
    return {(key(Act::Right) ? 1.0f : 0.0f) - (key(Act::Left) ? 1.0f : 0.0f),
            (key(Act::Forward) ? 1.0f : 0.0f) - (key(Act::Back) ? 1.0f : 0.0f)};
}

namespace {
// The drive the keys give besides the move: run, jump (noclip: fly up, a moving key) and fly down.
PlayerBody::Drive keyDrive(Input& in, glm::vec2 move, float yaw, float pitch, bool noclip, bool moveKeys) {
    PlayerBody::Drive d;
    d.move = move;
    d.yaw = yaw;
    d.pitch = pitch;
    d.run = held(in, Act::Run);
    d.jump = noclip ? moveKeys && held(in, Act::Jump) : held(in, Act::Jump);
    d.down = moveKeys && held(in, Act::Down);
    return d;
}
} // namespace

void Player::update(float dt, Input& in) {
    firstPerson_ = true;
    prevEye_ = camera_.position;
    applyFov();
    const CVar* sens = cvars().find("in_mouse_sens");
    const CVar* invert = cvars().find("in_invert_y");
    const float sensitivity = sens ? sens->asFloat() : 0.0025f;
    const bool invertY = invert && invert->asBool();
    // Mouse delta is only non-zero while captured (or injected by devtools).
    const glm::vec2 look = (mouseLook_ ? in.mouseDelta() : glm::vec2(0.0f)) * sensitivity * glm::vec2(1.0f, invertY ? -1.0f : 1.0f);
    if (look != glm::vec2(0.0f)) {
        orbit_.active = false;
        fly_.active = false;
        look_.active = false; // the human's mouse wins over scripted camera moves
        tracking_ = false;
    }
    camera_.yaw = wrapAngle(camera_.yaw - look.x);
    camera_.pitch = std::clamp(camera_.pitch - look.y, -kPitchLimit, kPitchLimit);

    const glm::vec2 keys = moveKeys(in);
    if (!updateCameraMoves(dt)) {
        body_->update(dt, keyDrive(in, keys, camera_.yaw, camera_.pitch, body_->noclip(), moveKeys_));
        if (body_->goalActive() && !tracking_ && !look_.active) easeAutopilotView(dt);
        syncCamera();
        if (tracking_) lookAt(track_);
    }
    body_->setFacing(camera_.yaw); // first person: the body faces the way the view looks
}

void Player::updateBody(float dt, Input& in, float moveYaw, const PlayerInput* rules) {
    firstPerson_ = false;
    prevEye_ = camera_.position;
    applyFov();
    look_.active = orbit_.active = fly_.active = false; // the first-person camera's own moves mean nothing here
    PlayerBody::Drive drive = keyDrive(in, moveKeys(in), moveYaw, 0.0f, body_->noclip(), moveKeys_);
    drive.input = rules;
    body_->update(dt, drive);
    if (tracking_) {
        const glm::vec3 d = track_ - body_->controller().position;
        if (d.x * d.x + d.z * d.z > 1e-6f) body_->setFacing(std::atan2(-d.x, -d.z));
    }
    syncCamera();
    camera_.yaw = body_->facing();
    camera_.pitch = 0.0f;
}

void Player::updatePossessed(float dt, const PlayerInput& intent) {
    firstPerson_ = false;
    prevEye_ = camera_.position;
    applyFov();
    look_.active = orbit_.active = fly_.active = false;
    PlayerBody::Drive drive;
    drive.move = intent.move; // moving cancels a goal (player_goto), as the keys do
    drive.yaw = intent.yaw;
    drive.input = &intent;
    body_->update(dt, drive);
    if (tracking_) {
        const glm::vec3 d = track_ - body_->controller().position;
        if (d.x * d.x + d.z * d.z > 1e-6f) body_->setFacing(std::atan2(-d.x, -d.z));
    }
    syncCamera();
    camera_.yaw = body_->facing();
    camera_.pitch = 0.0f;
}

bool Player::updateCameraMoves(float dt) {
    if (look_.active) {
        look_.t += dt;
        const float k = smoothstep01(look_.t / look_.duration);
        camera_.yaw = wrapAngle(look_.fromYaw + wrapAngle(look_.toYaw - look_.fromYaw) * k);
        camera_.pitch = look_.fromPitch + (look_.toPitch - look_.fromPitch) * k;
        if (look_.t >= look_.duration) look_.active = false;
    }
    const float eyeHeight = body_->settings().eyeHeight;
    if (fly_.active) {
        fly_.s = std::min(fly_.s + fly_.speed * dt, fly_.dist.back());
        camera_.position = flyPoint(fly_.s);
        body_->place(camera_.position - glm::vec3(0.0f, eyeHeight, 0.0f));
        const glm::vec3 d = flyPoint(fly_.s + 2.0f) - camera_.position; // look 2 m ahead along the curve
        if (glm::dot(d, d) > 1e-4f) {
            const float yaw = std::atan2(-d.x, -d.z);
            const float pitch = std::atan2(d.y, std::hypot(d.x, d.z));
            const float k = 1.0f - std::exp(-6.0f * dt); // light smoothing on top of the curve
            camera_.yaw = wrapAngle(camera_.yaw + wrapAngle(yaw - camera_.yaw) * k);
            camera_.pitch += (pitch - camera_.pitch) * k;
        }
        if (fly_.s >= fly_.dist.back()) fly_.active = false;
        return true;
    }
    if (orbit_.active) {
        orbit_.t += dt;
        const float total = orbit_.lapSeconds * orbit_.laps;
        const float a = glm::two_pi<float>() * std::min(orbit_.t, total) / orbit_.lapSeconds;
        body_->place(orbit_.centre + glm::vec3(orbit_.radius.x * std::sin(a), orbit_.height - eyeHeight,
                                              orbit_.radius.y * std::cos(a)));
        if (orbit_.t >= total) orbit_.active = false;
        syncCamera();
        lookAt(orbit_.centre);
        return true;
    }
    return false;
}

void Player::easeAutopilotView(float dt) {
    glm::vec3 point;
    if (!body_->lookAhead(point)) return;
    const glm::vec3 pos = body_->controller().position;
    const float desired = std::atan2(-(point.x - pos.x), -(point.z - pos.z));
    const float diff = wrapAngle(desired - camera_.yaw);
    const float step = diff * (1.0f - std::exp(-kViewEase * dt));
    camera_.yaw = wrapAngle(camera_.yaw + std::clamp(step, -kViewMaxRate * dt, kViewMaxRate * dt));
    camera_.pitch -= camera_.pitch * (1.0f - std::exp(-kViewEase * dt));
}

void Player::lookAngles(float yawDeg, float pitchDeg, float duration) {
    const float yaw = wrapAngle(glm::radians(yawDeg));
    const float pitch = std::clamp(glm::radians(pitchDeg), -kPitchLimit, kPitchLimit);
    body_->setFacing(yaw);
    if (duration > 0.0f) {
        look_ = {camera_.yaw, camera_.pitch, yaw, pitch, 0.0f, duration, true};
    } else {
        look_.active = false;
        camera_.yaw = yaw;
        camera_.pitch = pitch;
    }
}

void Player::lookAt(const glm::vec3& point, float duration) {
    const glm::vec3 d = point - camera_.position;
    lookAngles(glm::degrees(std::atan2(-d.x, -d.z)), glm::degrees(std::atan2(d.y, std::hypot(d.x, d.z))),
               duration);
}

void Player::glideTo(const glm::vec3& feet, float duration, bool ease) {
    orbit_.active = false;
    body_->glideTo(feet, duration, ease);
}

void Player::orbit(const glm::vec3& centre, glm::vec2 radius, float height, float lapSeconds, float laps) {
    body_->stop(GoalStatus::Cancelled);
    body_->place(body_->controller().position); // ends a glide
    tracking_ = false;
    orbit_ = {centre, radius, height, std::max(lapSeconds, 0.5f), std::max(laps, 0.01f), 0.0f, true};
}

void Player::flyThrough(const std::vector<glm::vec3>& pts, float speed) {
    body_->stop(GoalStatus::Cancelled);
    body_->place(body_->controller().position); // ends a glide
    orbit_.active = look_.active = tracking_ = false;
    // Sample a Catmull-Rom spline densely; arc length makes the speed constant.
    fly_ = {};
    const auto at = [&](int i) { return pts[std::clamp(i, 0, static_cast<int>(pts.size()) - 1)]; };
    for (int i = 0; i + 1 < static_cast<int>(pts.size()); ++i) {
        for (int k = 0; k < 24; ++k) {
            const float t = k / 24.0f, t2 = t * t, t3 = t2 * t;
            const glm::vec3 p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
            fly_.path.push_back(0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                                        (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3));
        }
    }
    fly_.path.push_back(pts.back());
    fly_.dist.push_back(0.0f);
    for (std::size_t i = 1; i < fly_.path.size(); ++i) {
        fly_.dist.push_back(fly_.dist.back() + glm::length(fly_.path[i] - fly_.path[i - 1]));
    }
    fly_.speed = std::max(speed, 0.1f);
    fly_.s = 0.0f;
    fly_.active = fly_.path.size() > 1;
    const glm::vec3 d = flyPoint(2.0f) - fly_.path.front();
    camera_.yaw = std::atan2(-d.x, -d.z);
    camera_.pitch = 0.0f;
}

glm::vec3 Player::flyPoint(float s) const {
    s = std::clamp(s, 0.0f, fly_.dist.back());
    const auto it = std::upper_bound(fly_.dist.begin(), fly_.dist.end(), s);
    const std::size_t i = std::clamp<std::size_t>(it - fly_.dist.begin(), 1, fly_.path.size() - 1);
    const float seg = fly_.dist[i] - fly_.dist[i - 1];
    return glm::mix(fly_.path[i - 1], fly_.path[i], seg > 0.0f ? (s - fly_.dist[i - 1]) / seg : 0.0f);
}

void Player::teleport(const glm::vec3& feet) {
    fly_.active = false;
    orbit_.active = false;
    body_->teleport(feet);
    syncCamera();
    prevEye_ = camera_.position; // no glide from where it was
}

void Player::setNoclip(bool on) {
    const bool was = body_->noclip();
    body_->setNoclip(on);
    if (was && !on) { // standing again where it flew to
        syncCamera();
        prevEye_ = camera_.position;
    }
}

Camera Player::viewCamera() const {
    Camera c = camera_;
    c.position = glm::mix(prevEye_, camera_.position, frameAlpha());
    return c;
}

void Player::registerWatches() {
    watch("pl_x", [this] { const PlayerController& b = body_->controller(); return b.position.x; }, "player feet x");
    watch("pl_y", [this] { const PlayerController& b = body_->controller(); return b.position.y; }, "player feet y (0 = floor)");
    watch("pl_z", [this] { const PlayerController& b = body_->controller(); return b.position.z; }, "player feet z");
    watch("pl_vx", [this] { const PlayerController& b = body_->controller(); return b.velocity.x; }, "velocity x");
    watch("pl_vy", [this] { const PlayerController& b = body_->controller(); return b.velocity.y; }, "velocity y");
    watch("pl_vz", [this] { const PlayerController& b = body_->controller(); return b.velocity.z; }, "velocity z");
    watch("pl_speed", [this] { const PlayerController& b = body_->controller(); return std::hypot(b.velocity.x, b.velocity.z); }, "horizontal speed");
    watch("pl_ground", [this] { const PlayerController& b = body_->controller(); return b.onGround ? 1.0 : 0.0; }, "1 when standing on ground");
    watch("pl_air_max", [this] { return body_->airMax(); }, "longest time off the ground since the last teleport, seconds");
    watch("pl_yaw", [this] { return glm::degrees(camera_.yaw); },
          "view yaw, degrees (0 = -Z/north, 90 = -X/west); under a game's own view, the way the body faces");
    watch("pl_pitch", [this] { return glm::degrees(camera_.pitch); }, "view pitch, degrees");
    watch("pl_first_person", [this] { return firstPerson_ ? 1.0 : 0.0; },
          "1 when the first-person view drives the player, 0 under a game's own view (a camera rig)");
    watch("pl_flying", [this] { return fly_.active || orbit_.active || body_->gliding() ? 1.0 : 0.0; },
          "1 during a fly-through, orbit or glide");
    watch("pl_noclip", [this] { return body_->noclip() ? 1.0 : 0.0; }, "1 when flying through walls");
    watch("pl_goal_active", [this] { return body_->goalActive() ? 1.0 : 0.0; }, "1 while the autopilot is moving");
    watch("pl_goal_arrived", [this] { return body_->goalStatus() == GoalStatus::Arrived ? 1.0 : 0.0; },
          "1 when the last goto arrived");
    watch("pl_goal_dist", [this] { return body_->goalDistance(); }, "horizontal distance to the goto target");
}

void Player::possess(PlayerBody* body) {
    if (suspended_) {
        held_ = body;
        return;
    }
    body_ = body ? body : &ownBody_;
    prevEye_ = body_->eye();
    syncCamera();
}

void Player::suspendPossession(bool on) {
    if (on == suspended_) return;
    if (on) {
        held_ = possessing() ? body_ : nullptr;
        body_ = &ownBody_;
        suspended_ = true;
        return;
    }
    suspended_ = false;
    PlayerBody* body = held_;
    held_ = nullptr;
    possess(body);
}

} // namespace dangine
