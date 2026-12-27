#pragma once
// Squadfare's reflected structs (dangine/reflect.h): the per-kind structs its data tables fill (a
// column per field, readRows) and the components a designer tunes in the studio's inspector (and
// tweaks). Called once from Squadfare::init and by every table reader before it reads (idempotent).
// Console sf_data_dump [file]: every table's rows as the game holds them, field by field.

namespace squadfare {

void registerSquadfareReflection();

} // namespace squadfare
