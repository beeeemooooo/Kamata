#pragma once
// A texture key as text (RT plan M-2): every field of the key, so that no two keys print alike. The material labels (docs/materials/labels.tsv) and the kamatatool commands name textures by this text, and the runtime's
// material table (render/frontend/material_table.h) looks them up by it, so there is one formatter for all of them.
#include <string>

#include "assets/geometry/texture_key.h"

namespace kamata::assets::geometry {

// "b23A0.w16.f5.1024x1024.p37A0.pf0.pl0.po0": base, buffer width, format, size, palette base, palette format, palette layout and palette offset.
std::string textureKeyText(const TextureKey& key);

}  // namespace kamata::assets::geometry
