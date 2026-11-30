#pragma once
// The main menu's dot lattice (`0x276738` calling `0x275AA8`; docs/status/k8/r.md "U0b part 3"): an 8 by 8 grid of cells, each 128 by 102 world units, in the plane z = 0, moved by the lattice's own block (its translation),
// seen through the menu's camera and projection, and drawn as textured triangle strips of the oval picture with the colour of table entry `0x7D`; the farther a vertex, the more transparent. Everything it needs is
// words the game holds when `0x275AA8` runs: the camera blocks `0x1DE0CB0` (nine floats) and `0x1DE0E10` (seven), the lattice block `*0x335030` (seven floats) and the colour word. Pure arithmetic from them, no game data.
//
// The builder draws the cells as textured triangles of the layer (`Triangle2d` with a texture, version 4 of the layer).
#include <array>
#include <cstdint>
#include <vector>

namespace kamata::render::menu {

// The words the lattice is made from (the trace's blocks at the tick, version 4).
struct LatticeWords {
  std::array<float, 9> projection{};   // the block `0x1DE0CB0`: focal length, x scale, y scale, the screen centre x and y (in the chip's units), near, far, the depth range's ends
  std::array<float, 7> camera{};       // the block `0x1DE0E10`: three angles, a spare word, the camera's position
  std::array<float, 7> lattice{};      // the block `*0x335030`: three angles, a spare word, a translation
  std::uint32_t colour = 0;            // the colour table's entry `0x7D`: red, green, blue bytes
  bool mirrored = false;               // the projection of `0x220B88` (x mirrored) instead of `0x220A90`: the game's word `gp - 0x5898`, 1 when set
};

// The constant the code holds (the executable's word `0x333710`): the texture's second coordinate step (0.6).
struct LatticeConstants {
  float textureStep = 0.6f;
};

struct LatticeVertex {
  float x = 0, y = 0;     // on the 640 by 448 layer
  float depth = 0;        // the projected depth (the chip's z)
  float u = 0, v = 0;     // in texels of the oval picture
  std::uint8_t alpha = 0; // 0 to 0x80
};
struct LatticeCell {
  std::array<LatticeVertex, 4> vertex{};   // a triangle strip: 0, 1, 2 and 1, 2, 3
};

// The cells of the lattice: the game's 8 by 8 at columns -4 to 3, and `extraLeft` more on the left, which a layer wider than 4:3 needs to be covered (the picture of 4:3 sits at the right edge, with the items it belongs to) (the cells repeat every 128 units). A cell with a vertex at or
// behind the camera (w not above a small positive number) or not finite is left out.
std::vector<LatticeCell> latticeCells(const LatticeWords& words, const LatticeConstants& constants, int extraLeft);

}  // namespace kamata::render::menu
