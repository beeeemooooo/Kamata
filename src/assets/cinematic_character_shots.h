#pragma once
// The cinematic character's per-shot facts (docs/formats/CINEMATIC.md 5.3): what the shot start `0x234300` and `0x235BA8` do to the character's record for each of the 3D shots that has one: which animation it plays, which
// of its 44 parts are hidden (and the mask the game switches to mid-shot), where it stands, the light, the morph phases, whether it casts the shadow, and the animation indices of the car rigs of the shots that have cars.
// The rules are the immediates of that code (D850, the kind of D820); the tables and the placement are words of the executable's data section, whose addresses are the release row `CinematicRelease::characterShots`.
#include <array>
#include <cstdint>

#include "assets/cinematic_shots.h"
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kCharacterShotParts = 44;   // the parts of the character's record (the record's count `+0xA710`): section 0 of the pack
inline constexpr std::uint32_t kCharacterLightWords = 21;  // `0x22D008`'s table: three directions (3 floats each), four colour vectors (3 floats each)
inline constexpr std::uint32_t kCharacterPhaseWords = 16;  // `0x2321D8`'s table: eight tick limits (the last of them -1), eight vertex-animation sections

// What `0x234300` does for one shot number.
struct CharacterShotRule {
  bool character = false;            // the shot makes the character's record (the slot `0x334F28`)
  std::uint8_t animation = 0;        // the record's `+0xA740`: the rotation and translation tracks (`CinematicCharacter::rotations[animation]`)
  std::int8_t keyAnimation = -1;     // the baked vertex-animation set `CinematicCharacter::vertexAnimations[keyAnimation + 22]` (section 0x1A + keyAnimation), -1 none
  bool extraPassesOff = false;       // `0x231E20`: the +0x86 flag of every part, which makes `0x22D810` skip the environment pass and the prelude
  bool shadow = false;               // `+0xA774` is the shadow record: `0x230FF8` and `0x22D748` run after the character
  std::uint16_t hideLaterAt = 0;     // `0x235BA8` copies the second mask when the shot's counter equals this (the draw of the next tick shows it); 0 never
  std::int8_t carA = -1, carB = -1;  // the animation indices of the car rigs the shot draws (`0x334F70` and `0x334F78`'s records' `+0xA740`), -1 none
};

// The rule of shot `shot` (0 to 39); the empty rule for a number past the table.
const CharacterShotRule& characterShotRule(std::uint32_t shot);

// The executable's words for one shot.
struct CharacterShotTables {
  bool present = false;                                            // a character shot
  std::array<std::uint16_t, kCharacterShotParts> hide{};           // 1 hides the part: `0x22D390` draws a part only when its `+0x82` is 0
  std::array<std::uint16_t, kCharacterShotParts> hideLater{};      // the mask after `CharacterShotRule::hideLaterAt`, when the rule has one
  std::array<float, 3> placement{};                                // the record's `+0x1990`, `+0x1994`, `+0x1998` when the shot has started: x times 16, y and z times -16 (`0x234300`'s last step)
  bool hasLight = false;
  std::array<float, kCharacterLightWords> light{};
  bool hasPhases = false;
  std::array<std::int32_t, kCharacterPhaseWords> phases{};
};

struct CinematicCharacterShots {
  std::array<CharacterShotTables, kCinematicShotSlots> shots{};
  const CharacterShotTables& at(std::uint32_t shot) const { return shots[shot]; }
};

// Reads the tables of every shot whose rule has a character. Refuses a word the image does not hold, a non-finite float, a hide word that is not 0 or 1, and a phase table that is not eight limits ending in -1 and sets below 26.
core::Outcome<CinematicCharacterShots> readCinematicCharacterShots(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
