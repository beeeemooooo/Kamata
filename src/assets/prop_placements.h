#pragma once
// Where the course's props stand (docs/behaviour/course-draw-passes.md 9): the placements of one course group, read from the executable's tables (`PropsRelease`) in the order the
// game's draw lists them, which is the order they are drawn in. A placement says which kind of prop it is and where it is; what the kind draws (a part of the props file, the lamps
// and the signs by the state of the start signal) is the picture's rule (`render::propPartOf`).
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

struct PropPlacement {
  std::uint32_t kind = 0;      // the record's first word: the part a static prop draws and the family of a lamp or a sign (docs/behaviour/course-draw-passes.md 9.1)
  float yaw = 0.0f;            // radians: the prop is the identity turned about y by it (`core::turnedAboutY`, as the game's `0x2CA720` turns it)
  float position[3] = {};      // the course's units (the cars' and the camera's)
};

// The placements of course group `group`. Fails for a group the table lacks, a pointer or a record outside the executable's file bytes, a list that does not end, a non-finite float.
core::Outcome<std::vector<PropPlacement>> readPropPlacements(const ExecutableImage& image, const ReleaseInfo& release, std::uint32_t group);

}  // namespace kamata::assets
