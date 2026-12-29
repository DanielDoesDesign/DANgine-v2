#pragma once
// C debug and D editor: the development groups of the frame, FIXED (docs/design/RENDER_PIPELINE.md).
//
//   C  world debug     lines, boxes, arrows, wire meshes, in world space
//      screen debug    text and quads, in screen space
//      dev tools ui    ImGui windows (the F12 overlay, the console, the Profiler, the control banner)
//   D  editor overlay  gizmos, outlines: meshes and wires, in world space
//      editor ui       the editor's ImGui panels
//
// New debug or editor drawing is built from these concepts; there is no fourth C stage or third D
// stage. Their stages are listed here and nowhere else, and nothing at run time can add one
// (render::addStage refuses C and D). Adding one is a decision for the user: do not grow these lists,
// or edit the checks below, to make something fit.
//
// The guards (asserts: an error in the `guard` log category, and debug builds stop; never silence one):
//   1  these lists are closed: the static_asserts below, and addStage refuses C and D (stages.cpp)
//   2  A and B are open but visible: a taken name or order is refused (stages.cpp)
//   3  the right pass and target: A and B within the frame, C2 inside its hook, C and D into their own
//      targets (engine/src/render/pipeline_guards.h, PassGuard)
//   4  ImGui stays off the picture: only C3 and D2 draw on its background and foreground lists
//      (pipeline_guards.h, imgui_lists)
// Their checks: the regression suite (ctest --preset regression, release build).

#include <iterator>

namespace dangine::render::stage {

inline constexpr const char* kWorldDebug = "world debug";
inline constexpr const char* kScreenDebug = "screen debug";
inline constexpr const char* kDevToolsUi = "dev tools ui";
inline constexpr const char* kEditorOverlay = "editor overlay";
inline constexpr const char* kEditorUi = "editor ui";

inline constexpr const char* kDebugStages[] = {kWorldDebug, kScreenDebug, kDevToolsUi};
inline constexpr const char* kEditorStages[] = {kEditorOverlay, kEditorUi};

static_assert(std::size(kDebugStages) == 3,
              "C (debug) has three stages by design: world debug, screen debug, dev tools ui. A new one goes "
              "through the user (docs/design/RENDER_PIPELINE.md, Guardrails).");
static_assert(std::size(kEditorStages) == 2,
              "D (editor) has two stages by design: editor overlay, editor ui. A new one goes through the user "
              "(docs/design/RENDER_PIPELINE.md, Guardrails).");

} // namespace dangine::render::stage
