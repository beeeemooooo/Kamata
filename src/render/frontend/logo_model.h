#pragma once
// The logo's model as the renderer draws it (docs/behaviour/render-logo.md 4; K3b logo L3b, D494): the five parts of the wordmark as plate, made once at load from the logo file, and the scene they are drawn in
// (the camera and the ambient light the game's set-up `0x2B8820` writes). Plain data, no graphics API: `LogoPass` uploads it. The game draws the parts with the car builder (`0x222EB8`): a base pass whose texel
// is black (it writes the depth) and an environment pass that adds the glass sphere's picture, at the ambient colour; both are the pass's, this is what they read.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/logo_file.h"
#include "assets/logo_words.h"
#include "core/outcome.h"
#include "render/frontend/logo_draw.h"

namespace kamata::render {

// One corner of one triangle, in the part's own frame (the file's units over 16: x across, y down, the plate's face towards -z).
struct LogoModelVertex {
  float position[3] = {};
  float normal[3] = {};
};

// A part's triangles in `LogoModel::vertices`, three vertices each: the first `environmentCount` vertices are the triangles of the blocks that are drawn a second time with the sphere's picture (types 6 to
// 9), the others only write the depth.
struct LogoModelPart {
  std::uint32_t first = 0, count = 0, environmentCount = 0;
};

// What the game's set-up gives the model's draw: the camera looks along +z from (0, 0, cameraZ) (`obj + 0x120`, the view matrix is a translation: its angles are 0), and a point at depth z from the camera is at
// (x, y * yScale) * focal / z from the middle of the field (`0x220988`'s projection, in the 640 x 224 field the logo is drawn in). The model's vertex colour is `ambient` alone: the three lights of the set-up have no effect in the oracle (render-logo.md 4).
struct LogoScene {
  float focal = 0.0f, yScale = 0.0f, cameraZ = 0.0f;
  float ambient = 0.0f;
};

struct LogoModel {
  std::vector<LogoModelVertex> vertices;
  std::array<LogoModelPart, kLogoParts> parts;
  std::uint32_t environmentImage = 0;   // the index in the logo file's images of the glass sphere (chain 1)
  LogoScene scene;
};

// Cuts the file's five parts into triangles (a strip's winding is not kept: the pass does not cull) and makes the scene from the executable's words and the set-up's immediates. Fails, saying what, for a
// model that is not five parts, a part with no triangle, a block with an index outside the mesh, or a file with no sphere picture.
core::Outcome<LogoModel> buildLogoModel(const assets::LogoFile& file, const assets::LogoSceneWords& words);

}  // namespace kamata::render
