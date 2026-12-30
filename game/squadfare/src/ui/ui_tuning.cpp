#include "ui/ui_tuning.h"

#include <dangine/data_tables.h>

namespace squadfare {

float uiTuning(std::string_view id, float fallback) {
    const dangine::DataTable* table = dangine::dataTable("ui_tuning");
    if (!table) return fallback;
    const int row = table->findRow(id);
    return row < 0 ? fallback : table->getFloat(row, "value", fallback);
}

} // namespace squadfare
