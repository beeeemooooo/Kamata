#pragma once
// The sprite tables the opening's layer writers read (docs/formats/MENU_INTRO.md 3): the executable's records of the four bodies `0x24AFB8`, `0x24B5B0`, `0x24BB88` and `0x24BFA0`, each sprite's texture word resolved
// to the picture of the pack it names, and the constants of the writers. Read at load from the user's executable; never stored in the program.
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/menu/menu_intro.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint8_t kNoIntroPicture = 0xFF;

// A sprite's texture and window: the picture of the pack its texture word names (the cell whose palette block is the word's and that holds the window), and the window in texels of that picture's sheet (the
// words of the record's two texture-coordinate registers, in sixteenths).
struct IntroSprite {
  std::uint8_t picture = kNoIntroPicture;
  float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
};

// `0x24AFB8`'s record (0x30 bytes): a sprite that grows in around a centre, and the one it settles into (its corners as the chip's coordinate words: x in the low half, y in the high, in sixteenths).
struct IntroGrowRecord {
  IntroSprite grow, settled;
  std::uint16_t centreX = 0, centreY = 0, halfWidth = 0, halfHeight = 0;
  std::uint32_t settledStart = 0, settledEnd = 0;
};
// `0x24B5B0`'s record of 0x18 bytes: a sprite at fixed corners.
struct IntroFixedRecord {
  IntroSprite sprite;
  std::uint32_t start = 0, end = 0;
};
// A record of 0x20 bytes: a sprite whose place the caller gives (its size in sixteenths of a pixel across and of a field line down, and a settled place the writer may use).
struct IntroPlacedRecord {
  IntroSprite sprite;
  std::int32_t width = 0, height = 0, x = 0, y = 0;
};

struct IntroTables {
  std::array<IntroGrowRecord, 18> grow;
  std::array<IntroFixedRecord, 8> pairs;
  std::array<IntroPlacedRecord, 3> labels;
  std::array<IntroPlacedRecord, 5> panels;
  IntroPlacedRecord corner;
  IntroSprite plate;     // `0x24A9D0`'s title plate: its packet's immediates (texture word, the two coordinate registers), resolved like a record's
  IntroSprite closing;   // `0x24BFA0`'s sprite: the immediates of its packet (a texture word and the two coordinate registers), resolved like a record's
  std::array<std::int32_t, 4> travelFrom{}, travelTo{};
  float growStep = 0, smoothStep = 0, smoothBase = 0, colourStep = 0, fadeStep = 0;
};

// The picture a texture word and window name: the cell with the word's palette block (bits 37 to 50) that holds the window (one texel more at the far sides: the sprites sample from half a texel in), searched in
// every picture; `kNoIntroPicture` when none does. Exposed for the tests.
std::uint8_t introPictureOf(const IntroPictures& pictures, std::uint64_t textureWord, std::uint32_t uv0, std::uint32_t uv1);

// Fails, saying what is wrong: an address the image does not hold, a texture word no picture's cell answers, a float that is not finite.
core::Outcome<IntroTables> readIntroTables(const ExecutableImage& image, const ReleaseInfo& release, const IntroPictures& pictures);

}  // namespace kamata::assets
