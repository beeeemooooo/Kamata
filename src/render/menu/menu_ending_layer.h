#pragma once
// The ending's pictures and letterbox bars as 2D geometry (K8, docs/status/k8/ending.md 4): what the staff roll's helpers `0x238578` (a picture) and `0x2389A0` / `0x238E48` (the bars, the wide ones before tick
// 0x4AB) write as inline packets. Pure: the helper's arguments and the pictures the host made in, quads and triangles out, in the menus' 640 by 448 layer space (the game's x = X - 1728, y = 2 * (Y - 1936), X and Y
// in pixels of the chip's coordinate). The picture is a sprite centred on the screen, its texture's size times the zoom, drawn adding its colour by alpha / 128 (the chip's ALPHA_2 0x68 with FIX = the alpha's
// low byte: three slots cross-fade by adding); the bars are black, solid at the edges with a 10-line gradient to clear inward.
#include <cstdint>
#include <array>
#include <optional>
#include <vector>

#include "render/frontend/layer2d.h"
#include "render/frontend/texture_id.h"
#include "view/ending_helpers.h"

namespace kamata::render::menu {

// What the host made of the ending's pack: the game's three picture slots (`0x237ED8` sends a record's picture into the next of three), each a texture of one size in texels that the host writes the slot's picture over
// when a record starts (host/ending_picture_fill.h). Without a texture a slot draws nothing.
inline constexpr std::size_t kEndingPictureSlots = view::ending_helpers::kPictureSlots;
struct MenuEndingArt {
  struct Picture {
    TextureId texture = kNoTexture;
    std::uint16_t width = 0, height = 0;
  };
  std::array<Picture, kEndingPictureSlots> slots;
};

// `0x238578(zoom, alpha, texture word, width, height)` for the picture of game slot `slot` (the kit's `extra[1]`): the quad, or nothing for an alpha of 0 or a slot the art lacks.
std::optional<Quad2d> endingPicture(std::uint32_t slot, std::uint32_t alpha, std::uint32_t width, std::uint32_t height, float zoom, const MenuEndingArt& art);

// The bars' geometry: two solid quads and two gradient strips (two triangles each).
struct EndingBars {
  std::vector<Quad2d> quads;
  std::vector<Triangle2d> triangles;
};
EndingBars endingBars(bool wide);

}  // namespace kamata::render::menu
