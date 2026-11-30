#pragma once
// The depth of field's tests in the renderer's depth (docs/behaviour/depth-of-field.md 3; the game's 0x240CB0): from the flyover's rectangle (`view::DepthOfFieldFacts`) to the depths and alphas the pass grades
// the picture by. The game turns the rectangle's distances into its 24-bit depth values by its own projection and steps them in four equal parts (`detail/dof_bands.h`: its integer arithmetic, kept); each
// test is then converted back to a view distance and into the renderer's reversed depth for the frame's camera. A pixel's alpha (its mask) is the alpha of the last test it passes: a far test passes the
// pixels beyond it, a near test the pixels at or nearer than it. Pure and plain float, so the stream's hash holds on both compilers.
#include "core/outcome.h"
#include "render/frontend/command_stream.h"
#include "view/view_facts.h"

namespace kamata::render {

// The stream's record from the facts and the camera's planes (the renderer's depth is reversed: 1 at the camera's near plane, 0 at its far one). No round trips, or a rectangle with no band (both lengths
// zero or less), is no depth of field. Fails, naming both pairs of planes, for a depth of field that is on and whose projection planes or the camera's are not a near plane below a far one.
core::Outcome<DepthOfField> planDepthOfField(const view::DepthOfFieldFacts& facts, const view::CameraFacts& camera);

}  // namespace kamata::render
