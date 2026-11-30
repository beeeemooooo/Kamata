#pragma once
// The ending's title cards, ticker, beams and lit grid as 2D geometry (K8, docs/status/k8/ending.md 5b): what the helpers of `0x247100` and `0x247690` write as inline packets, from their arguments and the game's own
// tables (`assets/menu/ending_cards.h`, converted by the host). Pure. The game's coordinates are the chip's: x and y in sixteenths of its pixel, the screen at (1728, 1936) pixels; the menus' layer is 640 by 448, so
// x = X / 16 - 1728 and y = 2 * (Y / 16 - 1936) (a row of the chip's field is two layer rows). The draws and their state, from the packets:
//   - the fade `0x2432F0(slot, alpha, 0)`: a black sprite over the whole screen, blended Cd * (1 - alpha / 128) (ALPHA_2 0x44);
//   - the letters `0x246A58`: the card's picture twice (the second a tenth smaller), the sprite's centre and half size moving over the card's length, colour 0x2a of 0x80 added (ALPHA_2 0x48), clipped to the chip's
//     scissor rows 22 to 201 (layer rows 44 to 403);
//   - the glow `0x2465F8`: the 16 by 16 tile `0x246340` draws, laid over the screen 15.6 by 11.8 times, and Cd * As (ALPHA_2 0x89) through the scissor: the grid of lit squares (the frame buffer is not read);
//   - the first card `0x2460D0`, the second `0x246660` and the ticker `0x246C88`: textured sprites added, the second card's line a one-row line;
//   - the beams `0x2471D8`: eight vertical lines converging on x = 58 (Cd * (1 + 1.625), ALPHA_2 0x49), one white line (added), then eight lines spreading out and fading (added), all through the scissor.
// Geometry only: the order the game links these packets in is the caller's (`menu_layer.cpp`).
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "render/frontend/layer2d.h"
#include "render/frontend/texture_id.h"

namespace kamata::render::menu {

// One rectangle of the pack's texture 0x38 the draws' texture words name: the block it was written to, its palette's, where it lay in that block's picture, and the sheet it is.
struct EndingCardTexture {
  std::uint32_t block = 0, palette = 0, x = 0, y = 0, width = 0, height = 0;
  TextureId texture = kNoTexture;
};

struct EndingCardRecordArt {
  std::uint64_t texture = 0;
  std::uint32_t uvFirst = 0, uvSecond = 0;
  std::int16_t rect[4] = {};     // the sprite's centre and half size, sixteenths
  std::int16_t change[4] = {};   // and what each gains over the card
};
struct EndingStripArt {
  std::uint64_t texture = 0;
  std::uint32_t uvFirst = 0, uvSecond = 0;
  std::int32_t width = 0, height = 0, pivotX = 0, pivotY = 0;
};

struct EndingCrewPieceArt {
  std::uint32_t uvFirst = 0, uvSecond = 0;
  std::int16_t x = 0, y = 0, dx = 0, dy = 0, width = 0, height = 0;
};

struct MenuEndingCardsArt {
  bool enabled = false;
  std::vector<EndingCardTexture> textures;
  std::uint32_t recordBase = 0;                // the address of the record table (a letters call names its record by address)
  std::array<EndingCardRecordArt, 16> records;
  std::array<EndingStripArt, 2> strips;
  std::array<EndingCrewPieceArt, 3> crew;
  std::uint64_t crewTexture = 0, tickerTexture = 0;   // the crew line's and the ticker's texture words
  TextureId glow = kNoTexture;                 // the grid tile laid 16 by 12 times (assets/menu/ending_cards.h)
};

// Each returns its quads in the layer's space, in the order the game draws them (the first at the back). A sprite whose picture the art lacks is left out and added to `*missing` (when given).
std::optional<Quad2d> endingFade(std::int32_t alpha);
std::vector<Quad2d> endingLetters(const MenuEndingCardsArt& art, std::uint32_t tick, std::uint32_t length, std::uint32_t record, std::size_t* missing = nullptr);
std::vector<Quad2d> endingFirstCard(const MenuEndingCardsArt& art, std::uint32_t tick, std::size_t* missing = nullptr);
std::vector<Quad2d> endingSecondCard(const MenuEndingCardsArt& art, std::uint32_t tick, std::size_t* missing = nullptr);
std::vector<Quad2d> endingTicker(const MenuEndingCardsArt& art, std::uint32_t tick, std::size_t* missing = nullptr);
std::vector<Quad2d> endingGlow(const MenuEndingCardsArt& art);
std::vector<Quad2d> endingBeams(std::uint32_t tick);

}  // namespace kamata::render::menu
