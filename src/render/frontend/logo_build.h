#pragma once
// The renderer's reading of the logo screen's facts (docs/behaviour/render-logo.md 2): `view::LogoFrame` holds the arguments of the game's draw calls of one tick; `buildLogoDraw` turns them into the
// primitives those calls draw, in the field the game draws in. Pure (no graphics API; built under the simulation's float rules so that the draw list is the same on both compilers): the same frame
// gives the same list on every run.
#include <array>
#include <cstdint>
#include <span>

#include "assets/logo_file.h"
#include "core/outcome.h"
#include "render/frontend/logo_draw.h"
#include "view/logo_frame.h"

namespace kamata::render {

// One piece of the logo's atlas as the game's table at `0x314678` has it (eleven rectangles, a literal here: D491 says why and when it goes): the rectangle of the atlas image it is cut from, in texels. The pieces are the letters n, a, m, c and o in two sharpnesses and
// the white "PRODUCED BY" (the last, `view::kLogoProducedPiece`).
struct LogoAtlasPiece {
  std::uint16_t x, y, width, height;
};
// The atlas is the logo file's chain 3 (docs/formats/LOGO.md 3).
inline constexpr std::uint32_t kLogoAtlasChain = 3;
inline constexpr std::size_t kLogoAtlasPieceCount = 11;
inline constexpr std::array<LogoAtlasPiece, kLogoAtlasPieceCount> kLogoAtlasPieces = {{{384, 0, 64, 32}, {192, 0, 64, 32}, {256, 0, 64, 32}, {128, 0, 64, 32}, {0, 32, 64, 32}, {448, 0, 64, 32},
                                                                                        {64, 0, 64, 32}, {320, 0, 64, 32}, {0, 0, 64, 32}, {64, 32, 64, 32}, {128, 32, 160, 16}}};

using LogoAtlasImages = std::array<std::uint32_t, kLogoAtlasPieceCount>;

// The index in the logo file's images of each atlas piece (`LogoSprite::image`), found by the piece's place in the atlas. Fails when an image of the atlas has a size other than its piece's or a piece has
// no image.
core::Outcome<LogoAtlasImages> logoAtlasImages(std::span<const assets::LogoImage> images);

// The draw list of one tick. Fails, saying what, for a sprite that names a piece the atlas does not have, a streak of a group the frame has no alpha for, a part with more sprites than it can hold, or a tick that
// draws more than a draw holds.
core::Outcome<LogoDraw> buildLogoDraw(const view::LogoFrame& frame, const LogoAtlasImages& atlasImages);

}  // namespace kamata::render
