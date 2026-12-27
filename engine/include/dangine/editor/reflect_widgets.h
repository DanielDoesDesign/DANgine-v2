#pragma once
// ImGui controls for reflected fields (reflect.h): one per field type, so any reflected struct or
// component is editable in the inspector without code of its own.
//
//   for (const FieldInfo& f : type.fields) if (fieldWidget(f, obj)) ...; // changed this frame
#include <dangine/reflect.h>

namespace dangine {

// The field's control (a checkbox, drag, colour picker or text box) under its label. True when the
// value changed this frame. `tweak`: the field is tweaked (tweaks.h): drawn in the tweak colour, with
// this text in its tooltip (where the tweak applies, the old value).
bool fieldWidget(const FieldInfo& field, void* obj, const char* tweak = nullptr);

} // namespace dangine
