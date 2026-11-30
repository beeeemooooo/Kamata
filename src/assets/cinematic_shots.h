#pragma once
// The opening cinematic's shots (docs/formats/CINEMATIC.md 5): what each shot is (a camera track of the character pack or one of the five cards, its pre-roll, which cars it draws) and the executable's per-shot
// tables the depth of field and the colour grade read. The rules are the immediates of the game's shot start `0x234300` and card counter `0x235F00` (constants of this code, docs/ARCHITECTURE.md D820); the
// tables are words of the data section, read once at load by `readCinematicShots`.
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kCinematicShotSlots = 40;  // shot numbers 0 to 39; the script plays 36 of them
inline constexpr std::uint32_t kCinematicViews = 4;       // the tables the pad word's bits 0x4 and 0x8 cycle through (the word `0x333BF0`, 0 at the start; CINEMATIC.md 5.2)
inline constexpr std::uint32_t kCinematicCards = 5;

enum class CinematicShotKind : std::uint8_t {
  None,    // a number the game has no case for (0, 20, 24, 27)
  Camera,  // a 3D shot: a camera track of the character pack
  Card,    // a 2D card of the character pack
};

// What `0x234300` does for a shot number.
struct CinematicShotRule {
  CinematicShotKind kind = CinematicShotKind::None;
  std::uint8_t section = 0;  // the character pack's section: the camera track (0x6C to 0x8B) or the card (0x8E to 0x92)
  std::uint8_t preroll = 0;  // ticks before the camera's first row (`0x334EB8`, 2 or 6): the 3D picture is not drawn and the camera does not advance
  std::uint8_t cars = 0;     // bit 0: the first car is drawn (`0x334E98` set to 0), bit 1: the second (`0x334E8C` set to 1)
  std::uint8_t flashDecay = 0;   // the camera flash the shot starts (`0x334F54` = 127.0, the step `0x334F24` = this): 6 for shot 1, 10 for shot 2, 12 for 3, 5, 18 and 38; 0 for none
};

// The rule of shot `shot` (0 to 39); the empty rule for a number past the table.
const CinematicShotRule& cinematicShotRule(std::uint32_t shot);

// How long each card shows, in ticks (`0x235F00`'s stack array: 0x78, 0x50, 0x50, 0x50, 0xF0), by card number (the card's section less 0x8E).
inline constexpr std::array<std::uint32_t, kCinematicCards> kCinematicCardTicks = {120, 80, 80, 80, 240};

// The depth of field of a 3D shot (the record `0x240CB0` takes through `0x235F70`): a rectangle (the far band's start, the near band's start, the far band's length, the near band's length, as the
// flyover's, docs/behaviour/depth-of-field.md 2) and the passes over the picture (a float of the table, converted by `0x2D2C40`).
struct CinematicDepthOfField {
  std::array<float, 4> rectangle{};
  std::uint32_t roundTrips = 0;
};

// The colour grade of a 3D shot (`0x2478C0`'s arguments, in order): the vector the three colour words are mixed by, the lerp `t` between the neutral colour matrix and the shot's (clamped to 0..1), and the two
// numbers of the tone curve. The meaning of the curve's numbers is the grade's own slice (docs/behaviour/cinematic.md).
struct CinematicGrade {
  std::array<float, 3> gain{};
  float blend = 0;
  float curveA = 0, curveB = 0;
};

struct CinematicShotTables {
  bool present = false;  // a 3D shot has both records; a card and a number with no case have none
  CinematicDepthOfField depthOfField;
  CinematicGrade grade;
};

struct CinematicShots {
  std::array<std::array<CinematicShotTables, kCinematicShotSlots>, kCinematicViews> views{};
  const CinematicShotTables& at(std::uint32_t view, std::uint32_t shot) const { return views[view][shot]; }
};

// Reads the eight tables of pointers and the records they name. Refuses a record the image does not hold, a pointer that is null for a 3D shot or not for a card, a non-finite float, and a round-trip count that
// is not a whole number from 0 to 16.
core::Outcome<CinematicShots> readCinematicShots(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
