#pragma once
// The Classes debug view's colour policy (RT M4), CPU only: which colour each material class, an unclassified key and an untextured material have, the palette of a scene (one packed colour per material) and the legend.
// Kept apart from the debug pass (the GPU side, rt_debug_pass.h) so that the pass and the executor's header need not see the material table.
#include <cstdint>
#include <string>
#include <vector>

#include "render/frontend/material_table.h"
#include "render/frontend/scene.h"

namespace kamata::render {

// The palette for `scene`: for each material the colour of its texture's class in `table` (`ClassSource::Fallback`: the unclassified colour; no texture: the untextured one). RGBA8 (R in the low byte) with alpha 255.
std::vector<std::uint32_t> rtMaterialPalette(const Scene& scene, const MaterialTable& table);

// The legend, one line per colour ("  #E02828 metal_painted"), for the tool or the host to print to its log.
std::string rtMaterialLegend();

}  // namespace kamata::render
