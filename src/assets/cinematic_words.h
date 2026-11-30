#pragma once
// The cinematic's projection words from the executable (docs/behaviour/cinematic.md 3.2): the scales `0x23E720` copies into the projection block (0.8 and 0.368 in the US release; the race's are 1.0 and 0.46).
#include <array>
#include <cstdint>
#include <vector>

#include "assets/cinematic_card_words.h"
#include "assets/cinematic_textures.h"
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"
#include "core/status.h"

namespace kamata::assets {

struct CinematicWords {
  float projectionXScale = 0.0f;
  float projectionYScale = 0.0f;
  float ringAngleScale = 0.0f;   // shot 37's rings (docs/behaviour/cinematic.md 4.2)
  float ringOffsetY = 0.0f;
  float ringProjectionY = 0.0f;   // `0x245AF8`'s projection words: the y scale it hands `0x2CAA08` (0.46)
  float ringFlashStep = 0.0f;
  std::array<std::int32_t, 3> fogColour{};   // the scene's fog colour as integers 0 to 255 (`0x23E668`; docs/behaviour/cinematic.md 3.5)
  std::array<float, 3> flareLight{};                                 // shot 2's flare (docs/behaviour/cinematic.md 4.5)
  std::array<std::array<std::uint16_t, 3>, 13> flareColours{};       // red, green, blue of each of its 13 pictures
  std::array<std::uint64_t, 14> flareTextures{};                     // the texture register each of its 13 pictures and the 14th, at the light, is drawn with
  std::array<std::uint16_t, 14> flarePictures{};                     // the picture each register names, once `resolveCinematicWords` has run (`kCinematicNoPicture` before)
  std::uint16_t ringPicture = kCinematicNoPicture;                   // shot 37's ring picture, named the same way
  CinematicCards cards;                         // the five cards' animations: the words and the pictures' tables (docs/behaviour/cinematic.md 4.6)
  std::array<float, 6> particleWords{};   // shots 13 and 36's particle system (docs/behaviour/cinematic.md 4.4)
};

// Refuses a word the image does not hold and a scale that is not positive and finite.
core::Outcome<CinematicWords> readCinematicWords(const ExecutableImage& image, const ReleaseInfo& release);

// Names the picture of every texture register the words hold (the five cards' tables and the flare's 14) with `resolver`, which plays each chain once: the one route from a register to a picture. Fails for a register that names
// nothing. Afterwards `picture` and `flarePictures` are set and the registers are not used again.
core::Status resolveCinematicWords(CinematicWords& words, CinematicTextureResolver& resolver);

}  // namespace kamata::assets
