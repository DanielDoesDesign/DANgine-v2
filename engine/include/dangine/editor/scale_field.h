#pragma once
// A scale's X, Y, Z drag with a lock toggle beside it (Unity's constrained proportions): locked, a
// change on one axis scales the other two by the same factor, so the shape keeps its proportions.
// Used by every scale in the editor (the inspector, the scene tree, the Mockup's parts).
//
//   if (scaleField("Scale", t.scale)) ...; // changed this frame
#include <glm/vec3.hpp>

namespace dangine {

// The lock is kept per label (ImGui's state storage, in the current window and ID scope), on at
// first. True when `scale` changed this frame. `speed`, `lo`, `hi`, `format`: as ImGui::DragFloat3.
bool scaleField(const char* label, glm::vec3& scale, float speed = 0.01f, float lo = 0.01f, float hi = 100.0f, const char* format = "%.2f");

} // namespace dangine
