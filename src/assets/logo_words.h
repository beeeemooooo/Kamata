#pragma once
// The words of the executable's data section the logo screen reads (docs/behaviour/logo-screen.md 2), as the release row `LogoRelease` names them. Read once at load from the user's executable; never stored
// in the program. The host hands them to `ui::LogoScreen` (the ui layer does not include this one).
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

struct LogoWords {
  float anchorY = 0.0f, expansion = 0.0f;
  float partStartAngle = 0.0f, partSweepAngle = 0.0f;
  std::array<std::int16_t, 5> letterX{};
  std::int16_t letterY = 0;
};

// Refuses a word the image does not hold, a float that is not finite, an expansion that is not positive, and letters whose y differs (the screen has one row for the five).
core::Outcome<LogoWords> readLogoWords(const ExecutableImage& image, const ReleaseInfo& release);

// The words of the model's scene (docs/behaviour/render-logo.md 4): the projection's focal length and the scale of its vertical axis (`0x220988`). The
// renderer's model is made from them; the program keeps no copy of the game's data.
struct LogoSceneWords {
  float focal = 0.0f, yScale = 0.0f;
};

// Refuses a word the image does not hold, a float that is not finite, and a focal length or a scale that is not positive.
core::Outcome<LogoSceneWords> readLogoSceneWords(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
