#pragma once
// How each gun's arm angle works back from its agent's aim spot (the GunAim in each gun's prefab file; not the
// source's: there the wheel set a pitch level). The spot is the agent's AimController's (on the level,
// within `radius` of the body: the source's aim_radius, GunController.update_aim_radius):
//   direct        the arm points straight at that point (the disc: down at the ground by a target,
//                 Tribes-style, while flying)
//   first_bounce  the arm's angle whose shot first touches the level at that point (the grenade:
//                 combat::solveLaunchPitch, the power unchanged)
// and `recoil` degrees kick the arm up each shot (the machine gun), up to recoil_max, while it eases
// back at recoil_recover degrees a second all the time: the climb is the kicks less the recovery (the
// machine gun: 1.5 x 7.5 shots a second (0.12 s is 8 ticks) = 11.25, less 6.25 = 5 degrees a
// second, 15 in 3 s held). A gun without one aims direct, without recoil.
#include <string>

namespace squadfare {

enum class AimMode { Direct, FirstBounce };

struct GunAim {
    AimMode mode = AimMode::Direct;
    float recoil = 0.0f, recoilMax = 0.0f, recoilRecover = 0.0f; // degrees, degrees, degrees / s
    float radius = 3.0f; // the aim spot's farthest from the body, metres (AimController.radius: 3)
};

const GunAim& gunAim(const std::string& gunId);

} // namespace squadfare
