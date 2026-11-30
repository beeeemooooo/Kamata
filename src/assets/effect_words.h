#pragma once
// The floats of the executable's data section the effects' picture reads (docs/behaviour/render-sparks.md 2), as the release row `EffectsRelease` names them: each is a word `n` bytes below the global
// pointer. Read once at load from the user's executable; never stored in the program.
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

struct EffectWords {
  float sparkSidewaysDivisor = 0.0f, sparkVerticalDivisor = 0.0f, sparkVerticalOffset = 0.0f;
  float sparkGravity = 0.0f, sparkVelocityFloor = 0.0f;
  float referenceFocal = 0.0f;
};

// Refuses a word the image does not hold, one that is not a finite number, and a divisor or the focal length that is not positive, so a release row that names something else cannot reach a draw.
core::Outcome<EffectWords> readEffectWords(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
