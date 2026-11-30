#pragma once
// The angle of the tachometer pointer (docs/behaviour/hud.md 5, the first branch of 0x251E78): the shown revs through the needle file's rule, as the game computes it at
// draw time. Plain float, the expression order of the original (no fused multiply-add).
#include <cstdint>

#include "assets/hud/needle_file.h"

namespace kamata::render::hud {

// The pointer's rotation in radians, clockwise on the screen; zero is the pointer as the file draws it. `revs` is the integer the HUD's record holds (the truncated engine
// revs): below the rule's `low` the angle is `(revs - low) * slopeBelow`, up to `high` it is `(revs - low) * slopeMiddle`, above it the way to `high` plus
// `(revs - high) * slopeAbove`. An angle of pi or more has one full turn taken off, once: nothing wraps the low side and a very large angle stays above pi.
// The differences of revs wrap as the original's 32-bit subtraction does.
[[nodiscard]] float needleAngle(const assets::HudNeedleRule& rule, std::int32_t revs);

}  // namespace kamata::render::hud
