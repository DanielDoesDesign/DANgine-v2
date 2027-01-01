#pragma once
// The characters as reference looks (dangine/look_references.h): each characters.json sheet's first
// idle frame facing the camera (south), at the sheet's size and feet, camera-facing as agents are drawn
// (agent_visual.cpp), and the player's own three-piece look (torso.h: partsLook). The studio's Mockup
// tab sets them beside a design, folder "Agents". Once.
namespace squadfare {

void registerCharacterLooks();

} // namespace squadfare
