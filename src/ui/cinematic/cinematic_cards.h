#pragma once
// The cinematic's five cards (`0x2456C8(card, counter)`, called once a tick by `0x235F00`; docs/behaviour/cinematic.md 4.6): a background (a gradient, a perspective grid of 15 by 22 cells that ripples, a dark fade), the
// bars (the picture the screen showed before, drawn again a few times with a low alpha), and the card's pictures, which grow in, flash and fade as functions of the card's counter. The game builds one packet list of it; here
// the same arithmetic gives the draw arguments, `view::CinematicCardPrimitive`, in the game's order. The grade's pass `0x2403C0` that ends the list is the grade's own slice. Nothing of the vector unit or the chip is kept:
// the grid's matrices are plain float matrices (`core`), the vertices' words are read as the places and texels they name.
#include <array>
#include <cstdint>
#include <vector>

#include "view/cinematic_frame.h"

namespace kamata::ui {

inline constexpr std::uint32_t kCinematicCards = 5;

// One picture of a card's table (docs/formats/CINEMATIC.md 6.4; `assets::CinematicCardPicture` without the register): the picture of the set (`view::kCinematicNoPicture` for none), the texel's corner and size, the offsets of the half
// sizes, the picture's centre in the chip's words and a counter threshold.
struct CinematicCardPicture {
  std::uint16_t picture = view::kCinematicNoPicture;
  std::int16_t u = 0, v = 0, du = 0, dv = 0, left = 0, top = 0;
  std::uint16_t cx = 0, cy = 0;
  std::int16_t threshold = 0;
};

// A card's pictures: the ones that come on in turn, the grid's block (`picture`, and the corner and size of the part the cells show in `u`, `v`, `du`, `dv`), the ones that fly in from both sides and the ones that settle
// (cards 0 to 3: the first, then the one that fades out; card 4: the picture that blends normally, the first, the one with the wave).
struct CinematicCardTable {
  std::vector<CinematicCardPicture> coming;
  CinematicCardPicture grid;
  std::vector<CinematicCardPicture> flying;
  std::vector<CinematicCardPicture> settled;
};

struct CinematicCardLook {
  float rise = 0.0f, fall = 0.0f, growRate = 0.0f;
};

// The executable's floats the cards read (docs/formats/CINEMATIC.md 6.4; `assets::CinematicCardWords`, field for field).
struct CinematicCardWords {
  float waveSlope = 0.0f, waveLimit = 0.0f, waveDamp = 0.0f, cosineRate = 0.0f;
  float farPlane = 0.0f, depthMax = 0.0f;
  float gridTop = 0.0f, columnStep = 0.0f, rowStep = 0.0f;
  float card0ScaleRate = 0.0f, card0Offset = 0.0f;
  float card1BlendRate = 0.0f, card1OffsetRate = 0.0f, card1Scale = 0.0f;
  float card2BlendRate = 0.0f, card2OffsetRate = 0.0f, card2Scale = 0.0f;
  float card3BlendRate = 0.0f, card3OffsetRate = 0.0f;
  float card4ScaleRate = 0.0f, card4Offset = 0.0f;
  std::array<CinematicCardLook, kCinematicCards> looks{};
  float waveRate = 0.0f, waveHeightBase = 0.0f, waveScaleExtra = 0.0f, waveHeightScale = 0.0f;
  std::array<float, 16> sizeTable{};
};

struct CinematicCardsPlan {
  CinematicCardWords words;
  std::array<CinematicCardTable, kCinematicCards> tables;
};

// Whether card `card`'s tables hold every picture its draw indexes (a list of coming pictures, the flying ones in the numbers the card draws, the settled ones).
bool cinematicCardTablesComplete(const CinematicCardsPlan& plan, std::uint32_t card);

// The draws of card `card` (0 to 4) at its counter `counter` (0 on its first tick; the cards last 120, 80, 80, 80 and 240 ticks). `fieldOffset` is the chip's offset of the picture the bars draw, 0 or 8 (a half line in
// the 12.4 words, which the game alternates with its frame buffers [measured: 0 on odd game ticks, 8 on even, over all 600 card ticks]): the flow knows which buffer is shown.
std::vector<view::CinematicCardPrimitive> cinematicCard(const CinematicCardsPlan& plan, std::uint32_t card, std::uint32_t counter, std::uint32_t fieldOffset);

}  // namespace kamata::ui
