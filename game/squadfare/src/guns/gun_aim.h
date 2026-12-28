#pragma once
// How each gun's arm angle follows the cursor (assets/data/gun_aim.csv; not the source's: the iso
// camera's aim aid). The cursor's ray meets the level (AimController::ground); the gun aims there:
//   direct        the arm points straight at that point (the disc: down at the ground by a target,
//                 Tribes-style, while flying)
//   first_bounce  the arm's angle whose shot first touches the level at that point (the grenade:
//                 combat::solveLaunchPitch, the power unchanged)
// and `recoil` degrees kick the arm up each shot (the machine gun), up to recoil_max, while it eases
// back at recoil_recover degrees a second all the time: the climb is the kicks less the recovery (the
// machine gun: 1.5 x 7.5 shots a second (0.12 s is 8 ticks) = 11.25, less 6.25 = 5 degrees a
// second, 15 in 3 s held). A gun not in the table aims direct, without recoil.
#include <string>

namespace squadfare {

enum class AimMode { Direct, FirstBounce };

struct GunAim {
    AimMode mode = AimMode::Direct;
    float recoil = 0.0f, recoilMax = 0.0f, recoilRecover = 0.0f; // degrees, degrees, degrees / s
};

const GunAim& gunAim(const std::string& gunId);

} // namespace squadfare
