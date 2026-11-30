#pragma once
// The character's per-shot facts (docs/formats/CINEMATIC.md 5.3, docs/behaviour/cinematic.md 7.5): the plan the caller converts once from what `assets` read (`assets::characterShotRule`, `CinematicCharacterShots`), and
// the pure function that says, at a shot's counter, which parts are hidden, where the character stands and how it is lit. The counter is the shot's row index as `0x235BA8` reads it (the word `0x334EC4`, before the tick's
// increment): the mask the game switches to at a given counter shows from the next tick's draw.
#include <array>
#include <cstdint>

#include "core/vec4.h"
#include "view/cinematic_character_facts.h"

namespace kamata::ui {

inline constexpr std::uint32_t kCharacterLightWords = 21;

// One shot's rule and tables, in the layers' own types (the first fields are `assets::CharacterShotRule`'s, the rest `assets::CharacterShotTables`').
struct CharacterShotPlan {
  bool character = false;
  std::uint8_t animation = 0;
  std::int8_t keyAnimation = -1;
  bool extraPassesOff = false;
  bool shadow = false;
  std::uint16_t hideLaterAt = 0;
  std::array<std::int8_t, 2> cars{-1, -1};
  std::array<std::uint8_t, view::kCinematicCharacterParts> hide{}, hideLater{};
  std::array<float, 3> placement{};
  bool hasLight = false;
  std::array<float, kCharacterLightWords> light{};
  bool hasPhases = false;
  std::array<std::int32_t, view::kCinematicPhaseWords> phases{};
};

// The light of a shot from its table (`0x22D008` then `0x2CA8E8` and `0x2CA9A0`): the three directions with the first of each negated (`0x22D008`) and then all three negated and normalised, as the columns of the basis; the
// four colour vectors (each word halved) as the rows of `colours`. A table of zeros (no light) gives the zero matrices.
view::CinematicLight characterLight(const std::array<float, kCharacterLightWords>& table);

// The facts at `counter` for a shot with the plan `shot`. A shot with no character (cars only) has `present` false and the cars' animations.
view::CinematicCharacterFacts characterFacts(const CharacterShotPlan& shot, std::uint32_t counter);

}  // namespace kamata::ui
