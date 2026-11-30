#pragma once
// The ending's part of the menus' load (K8, docs/status/k8/ending.md): reads entry 900 once (`assets::readEndingArt`), appends its sheets to the menus' art (the three picture slots, the staff roll's fonts, the title
// cards' cells and the lit grid), tells the layers where each is, and keeps the pack for the late picture fill (`MenuData::endingPictures`). Not fatal: without it the ending shows its bars only, and the log says why.
#include "host/menu_data.h"

namespace kamata::host {

// Called by `MenuData::make` once the layers exist and before the sheets are handed to a recorder: `data.art.sheets` grows, `data.layers` and `data.endingPictures` are set.
void loadEndingArt(MenuData& data);

}  // namespace kamata::host
