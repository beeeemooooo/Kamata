#pragma once
// The HUD's meshes: coloured triangle strips in sixteenths of a unit, the one layout the tachometer's pointer (formats/HUD.md 5) and the glyphs of the mesh text (HUD.md 6) share. A mesh is
// a u16 strip count, a u16 the drawing does not read, then per strip a u32 vertex count and its vertices.
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

// One vertex: the position in sixteenths of the mesh's own unit (the drawing's scale turns a unit into screen pixels) and the depth, which a flat screen ignores, and the index of the vertex's
// colour in the HUD's colour table (the offset added to it is the draw's).
struct HudMeshVertex {
  std::int16_t x = 0, y = 0, z = 0;
  std::uint16_t colourIndex = 0;
};

// A triangle strip, drawn Gouraud-shaded and alpha-blended in the order the mesh lists them (the first at the back).
struct HudMeshStrip {
  std::vector<HudMeshVertex> vertices;
};

using HudMesh = std::vector<HudMeshStrip>;

// Reads one mesh from `bytes` (which may be longer: the mesh ends with its last strip). Fails, saying what is wrong, for a mesh with no strip or a strip that runs past the bytes.
core::Outcome<HudMesh> readHudMesh(std::span<const std::uint8_t> bytes);

}  // namespace kamata::assets
