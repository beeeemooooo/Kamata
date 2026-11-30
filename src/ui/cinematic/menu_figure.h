#pragma once
// The main menu's figure, posed and projected (the viewer `0x2364F0`; docs/formats/MENU_FIGURE_PACK.md): the menus' skinned character is the cinematic's library at work (the same skeleton evaluator
// `0x230658`, skin matrices and four-bone skin program), drawn flat. So a tick is the rig of character_rig.h at the track frame, the position program of character_skin.h through the world matrices, the camera
// row's look-at (cinematic_camera.h) and the cinematic's projection (lens times 0.8 across and 0.368 down, the screen centre at the chip's 2048: `0x22CB88`), each corner mapped to the menus' 640 x 448 screen
// (the field's offset 1728, 1936 taken off, a field line two of the screen's rows). Pure functions of plain data: the assets layer's structures are copied into these by the caller.
#include <array>
#include <cstdint>
#include <vector>

#include "core/vec4.h"
#include "ui/cinematic/character_rig.h"
#include "ui/cinematic/character_skin.h"
#include "ui/cinematic/cinematic_plan.h"

namespace kamata::ui {

// One part of the figure: its vertices (the file's integers), its skin (groups and weights; none for a rigid part, which follows `rigidBone`) and its triangles (the strips cut into triangles, corners as
// indices into `positions`).
struct FigurePart {
  std::vector<std::array<std::int16_t, 3>> positions;
  std::vector<SkinGroup> groups;
  std::vector<std::array<std::uint8_t, 4>> weights;
  std::vector<std::array<std::uint16_t, 3>> triangles;
};

struct FigureModel {
  CharacterSkeleton skeleton;
  float positionScale = 0.0f;
  std::uint16_t rigidBone = 0;   // the bone every rigid part follows (`0x236998` writes 3 at each part's +0x78)
  std::vector<FigurePart> parts;
};

// What a tick sees the figure through: the character's world position (work + 0x1990), the camera row and the projection's two scales.
struct FigureView {
  core::Vec4 position{};
  CinematicCameraRow camera;
  float xScale = 0.0f, yScale = 0.0f;
};

// A triangle on the menus' 640 x 448 screen.
struct FigureTriangle {
  std::array<float, 2> a{}, b{}, c{};
};

// The figure's triangles at `frame` seen through `look`, appended to `out` (cleared first). A triangle with a corner on or behind the camera's plane is left out (the figure stands in front of a fixed camera:
// none is, on the disc's data). Returns false, with `out` empty, when the frame does not match the skeleton. `scratch` is the caller's buffer of skinned positions, kept between ticks.
bool figureTriangles(const FigureModel& model, const CharacterFrame& frame, const FigureView& look, std::vector<FigureTriangle>& out, std::vector<core::Vec4>& scratch);

}  // namespace kamata::ui
