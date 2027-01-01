#pragma once
// The Entity tab's list of every component in the code (component_index.h), under its prefabs: for
// reviewing what is used, and what is left over from another game.
#include <string>

namespace dangine {

// The list. The source is read on a thread of its own the first time it shows.
void componentCatalogueList();
// True while one of the list is picked: the panel at the right shows it instead of the bench's entity.
bool isCatalogueComponentPicked();
void clearCatalogueComponent();
// The picked one: what it is, its fields as written in the code, the files that use it.
void catalogueComponentDetails();
// A table of a component's fields and their types, by its full name ("dangine::combat::Health"), for the
// inspector of what stands on the bench; `filesButton`: and a button to its files (the Entity tab shows them).
void componentFieldDocs(const std::string& full, bool filesButton);
// Where a component is defined, by its full name: false until the source is read, or when it is not found.
bool findComponentDefinition(const std::string& full, std::string& file, int& line);
// The console command ed_components. Once.
void registerComponentCatalogue();

} // namespace dangine
