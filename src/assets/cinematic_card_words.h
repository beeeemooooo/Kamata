#pragma once
// The executable's words the cinematic's five cards read (`0x2456C8` and what it calls; docs/behaviour/cinematic.md 4.6, docs/formats/CINEMATIC.md 6.4), read once at load and named: the floats of `0x333280` to `0x33332F`, the
// size table of `0x244288`, and the pictures' tables (32 bytes a picture) with the grids' blocks between them. The code reaches them by address; here a card's tables are lists and a picture has a name, so nothing above `assets`
// indexes the executable.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/cinematic_shots.h"
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint16_t kCinematicNoPicture = 0xFFFF;

// One 32-byte record of a card's table (`0x2445E8`, `0x2443C0`): the TEX0 register of the picture, the texel's corner and size, the offsets of the half sizes, the picture's centre in the chip's words and a counter threshold.
// `texture` is the register as stored; `resolveCinematicWords` names the picture it reads in `picture`, and the plan takes that.
struct CinematicCardPicture {
  std::uint64_t texture = 0;
  std::uint16_t picture = kCinematicNoPicture;
  std::int16_t u = 0, v = 0, du = 0, dv = 0, left = 0, top = 0;
  std::uint16_t cx = 0, cy = 0;
  std::int16_t threshold = 0;
};

// A card's pictures, in the order the table keeps them: the ones that come on in turn (`0x2443C0`), the grid's block (a texture and the corner and size, `u`, `v`, `du`, `dv`, of the part of it the cells show), the ones that
// fly in from both sides, and the ones that settle. Cards 0 to 3 settle two (the first, then the one that fades out); card 4 three (the picture that blends normally, the first, the one with the wave).
struct CinematicCardTable {
  std::vector<CinematicCardPicture> coming;
  CinematicCardPicture grid;
  std::vector<CinematicCardPicture> flying;
  std::vector<CinematicCardPicture> settled;
};

// What sizes a card's pictures: the scale `c * rise + 2.0` while its counter `c` is under 40 and `(c - 40) * fall + 1.0` after, and the rate at which the coming pictures' scale grows.
struct CinematicCardLook {
  float rise = 0.0f, fall = 0.0f, growRate = 0.0f;
};

struct CinematicCardWords {
  // The grid's ripple and steps (`0x243100`, `0x243540`), shared by the five cards.
  float waveSlope = 0.0f, waveLimit = 0.0f, waveDamp = 0.0f, cosineRate = 0.0f;
  float farPlane = 0.0f, depthMax = 0.0f;   // the grid's projection (`0x2CAA08`)
  float gridTop = 0.0f, columnStep = 0.0f, rowStep = 0.0f;
  // The backgrounds' grids: card 0 grows its scale by `scaleRate` a tick from 1.0 and shifts by `offset`; card 4 the same from 2.0; cards 1 to 3 blend two views at `blendRate` a tick and shift by `offsetRate` a tick of a counter,
  // and cards 1 and 2 scale by `scale`.
  float card0ScaleRate = 0.0f, card0Offset = 0.0f;
  float card1BlendRate = 0.0f, card1OffsetRate = 0.0f, card1Scale = 0.0f;
  float card2BlendRate = 0.0f, card2OffsetRate = 0.0f, card2Scale = 0.0f;
  float card3BlendRate = 0.0f, card3OffsetRate = 0.0f;
  float card4ScaleRate = 0.0f, card4Offset = 0.0f;
  std::array<CinematicCardLook, kCinematicCards> looks{};
  // Card 4's last two pictures (the wave, `0x2452B0`): the sine's rate, the base of its height, the extra scale of the first of the two and the height's scale for it.
  float waveRate = 0.0f, waveHeightBase = 0.0f, waveScaleExtra = 0.0f, waveHeightScale = 0.0f;
  std::array<float, 16> sizeTable{};   // `0x244288`: four blocks of four floats, the picture's size over the ticks since it came on
};

struct CinematicCards {
  CinematicCardWords words;
  std::array<CinematicCardTable, kCinematicCards> tables;
};

// Reads the words and the tables. Refuses a word the image does not hold, a float that is not finite, and a release whose `cardTablesBytes` is not the five cards' tables laid end to end.
core::Outcome<CinematicCards> readCinematicCards(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
