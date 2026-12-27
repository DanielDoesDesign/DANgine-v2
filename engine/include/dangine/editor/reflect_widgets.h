#pragma once
// ImGui controls for reflected fields (reflect.h): one per field type, so any reflected struct or
// component is editable in the inspector without code of its own.
//
//   for (const FieldInfo& f : type.fields) if (fieldWidget(f, obj)) ...; // changed this frame
#include <dangine/reflect.h>

namespace dangine {

// The field's control (a checkbox, drag, colour picker or text box) under its label. True when the
// value changed this frame. `marked`: drawn in the tweak colour (a value that differs from its source).
bool fieldWidget(const FieldInfo& field, void* obj, bool marked = false);
// Every field of `type` in `obj`; true when one changed (`changed` gets which, when given).
bool typeWidgets(const TypeInfo& type, void* obj, const FieldInfo** changed = nullptr);

} // namespace dangine
