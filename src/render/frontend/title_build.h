#pragma once
// The renderer's reading of the title screen's facts (docs/behaviour/render-title.md): `view::TitleFrame` holds the arguments of the game's draw calls of one tick (`0x24A030` and the draw functions it
// calls); `buildTitleDraw` turns them into the primitives those calls draw, as a `ScreenDraw`. Pure (no graphics API; built under the simulation's float rules so that the list is the same on both
// compilers): the same frame gives the same list on every run.
//
// The pictures the primitives read are the title's images: the pictures of the executable's run (`assets::PictureRun`, in its order) and after them the 64 pictures of the grid (`titleGridAlpha`), which the
// game draws into a small target every tick and Kamata makes once, one for each place of the grid's slide.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/title_art.h"
#include "core/outcome.h"
#include "render/frontend/screen_draw.h"
#include "view/title_frame.h"

namespace kamata::render {

// The grid's picture (`0x249A30`): 16 lines in a target of 16 x 16 pixels, magnified four times into one of 64 x 64 with a slide across of `shift` sixteenths of a pixel of the small one. The lines
// are four pixels apart, so the picture repeats every 64 sixteenths: there are 64 of them.
inline constexpr std::uint32_t kTitleGridSize = 64;
inline constexpr std::uint32_t kTitleGridImages = 64;

// The alpha bytes of the grid's picture for `shift` (the game's bytes: 0x80 is one; a cell is 0xB0, a line 0x68, the magnification blends them), rows after rows.
std::vector<std::uint8_t> titleGridAlpha(std::uint32_t shift);

// Where a picture of the run lies in the chip's buffers, as the game's draws name it.
struct TitlePiece {
  std::uint32_t block = 0, paletteBlock = 0;
  std::uint32_t x = 0, y = 0, width = 0, height = 0;
};

// The title's images by what the draws need of them: image i (i below `pieces.size()`) is picture i of the run.
struct TitleAtlas {
  std::vector<TitlePiece> pieces;
  std::array<std::uint32_t, 2> glow{};   // the images of the two glows' colours: the first layer's (blue), the second's (red)
  std::uint32_t gridFirst = 0;           // the image of the grid's picture for shift 0; shift s is `gridFirst + s % kTitleGridImages`. Set by whoever lays the images out (`TitlePictures`)
};

// The atlas of the run's pictures. Fails when the two colour pictures the glows read (16 x 16, side by side in the buffer the game's code names) are not among them.
core::Outcome<TitleAtlas> titleAtlas(std::span<const assets::RunPicture> pictures);

// The draw list of one tick. Fails, saying which, for a sprite whose texture word names a picture the run does not hold or a rectangle outside it.
core::Outcome<ScreenDraw> buildTitleDraw(const view::TitleFrame& frame, const TitleAtlas& atlas);

}  // namespace kamata::render
