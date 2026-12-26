#include <dangine/sprites8/direction.h>

#include <array>
#include <cctype>
#include <cmath>
#include <string>

namespace dangine::sprites8 {

namespace {
constexpr std::array<const char*, kDirs> kNames = {"up", "up_right", "right", "down_right", "down", "down_left", "left", "up_left"};
constexpr float kPi = 3.14159265358979f;

// Clockwise angle on screen in degrees, [0, 360): 0 Up, 90 Right, 180 Down, 270 Left.
float screenAngle(float facingYaw, float cameraYaw) {
    const float rel = (facingYaw - cameraYaw) * 180.0f / kPi; // + turned left of the camera's view
    float c = std::fmod(-rel, 360.0f);
    if (c < 0.0f) c += 360.0f;
    return c;
}

Dir wrap(int i) { return static_cast<Dir>(((i % kDirs) + kDirs) % kDirs); }
int ringDistance(int a, int b) {
    const int d = std::abs(a - b) % kDirs;
    return d > kDirs / 2 ? kDirs - d : d;
}
} // namespace

const char* dirName(Dir d) { return kNames[static_cast<std::size_t>(d) % kDirs]; }

std::optional<Dir> dirFromName(std::string_view name) {
    std::string n;
    for (char ch : name) n += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (n == "left_up") n = "up_left";
    if (n == "right_up") n = "up_right";
    if (n == "left_down") n = "down_left";
    if (n == "right_down") n = "down_right";
    for (int i = 0; i < kDirs; ++i)
        if (n == kNames[static_cast<std::size_t>(i)]) return static_cast<Dir>(i);
    return std::nullopt;
}

float cameraYawFromDir(int cameraDir) { return -static_cast<float>(((cameraDir % 8) + 8) % 8) * (kPi / 4.0f); }

Dir pickDir8(float facingYaw, float cameraYaw) {
    return wrap(static_cast<int>(std::floor(screenAngle(facingYaw, cameraYaw) / 45.0f + 0.5f)));
}

Dir pickDir(float facingYaw, float cameraYaw, std::uint8_t available, Dir previous) {
    const Dir want = pickDir8(facingYaw, cameraYaw);
    if (available == 0 || (available & dirBit(want))) return want;
    const int k = static_cast<int>(want);
    const Dir ccw = wrap(k - 1), cw = wrap(k + 1);
    const bool hasCcw = available & dirBit(ccw), hasCw = available & dirBit(cw);
    if (hasCcw && hasCw) {
        if (previous == ccw || previous == cw) return previous;
        float off = screenAngle(facingYaw, cameraYaw) - static_cast<float>(k) * 45.0f; // -22.5..22.5 from the centre
        if (off > 180.0f) off -= 360.0f;
        if (off < -180.0f) off += 360.0f;
        if (std::fabs(off) > 1e-3f) return off < 0.0f ? ccw : cw;
        // Dead on: the one nearer Down (facing the camera).
        return ringDistance(static_cast<int>(ccw), 4) <= ringDistance(static_cast<int>(cw), 4) ? ccw : cw;
    }
    if (hasCcw) return ccw;
    if (hasCw) return cw;
    for (int step = 2; step <= kDirs / 2; ++step) {
        if (available & dirBit(wrap(k - step))) return wrap(k - step);
        if (available & dirBit(wrap(k + step))) return wrap(k + step);
    }
    return want;
}

} // namespace dangine::sprites8
