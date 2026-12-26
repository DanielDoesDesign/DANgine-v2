#pragma once
// Which of a character sheet's directions to show: the way the entity faces in the world, seen from
// the camera's direction. Angles are yaws in radians, + turning left (counter-clockwise seen from
// above), 0 facing north (-Z), as Camera::yaw and Transform::yawDeg (in degrees there).
#include <cstdint>
#include <optional>
#include <string_view>

namespace dangine::sprites8 {

// A direction on screen, clockwise from Up (the character's back: it faces away from the camera).
enum class Dir : std::uint8_t { Up, UpRight, Right, DownRight, Down, DownLeft, Left, UpLeft };
inline constexpr int kDirs = 8;

// "up", "up_right", "right", "down_right", "down", "down_left", "left", "up_left".
const char* dirName(Dir d);
// The name back; also the source sheets' spelling with the side first ("left_down", "Right_Up"),
// any case.
std::optional<Dir> dirFromName(std::string_view name);

// The camera's direction as the camera rig gives it (0..7: 0 north (-Z), clockwise in 45 degree
// steps) as a yaw in radians.
float cameraYawFromDir(int cameraDir);

// The nearest of the eight directions for an entity facing `facingYaw`, seen by a camera looking
// along `cameraYaw`: facing the way the camera looks is Up, facing the camera is Down, turned to
// the camera's left is Left.
Dir pickDir8(float facingYaw, float cameraYaw);

// As pickDir8, limited to the directions a sheet has (`available`, bit 1 << Dir). The source sheets
// have six (no Left or Right): there a side view becomes the diagonal next to it that was shown
// before (`previous`), else the one the exact angle leans to (dead side-on: the one facing the
// camera). A direction with no neighbour either takes the nearest one there is.
Dir pickDir(float facingYaw, float cameraYaw, std::uint8_t available, Dir previous);

inline constexpr std::uint8_t dirBit(Dir d) { return static_cast<std::uint8_t>(1u << static_cast<int>(d)); }
inline constexpr std::uint8_t kAllDirs = 0xFF;
inline constexpr std::uint8_t kSixDirs = static_cast<std::uint8_t>(kAllDirs & ~(1u << 2) & ~(1u << 6)); // no Right, Left

} // namespace dangine::sprites8
