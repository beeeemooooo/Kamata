#pragma once
// The light of a car or of a scenery object as the view's contract holds it (docs/behaviour/view.md 4), from the original's two light matrices. One function for every caller that lights a car: the race's view adapter and
// the opening cinematic's cars.
#include "core/vec4.h"
#include "view/view_facts.h"

namespace kamata::host {

// `directions`: the original's matrix transposed at the load so that column i is light i's direction (towards the light); `colours`: row i is light i's colour and row 3 is the ambient. Ours, assumed from the matrices' shapes and values.
view::LightFacts lightFactsOf(const core::Mat4& directions, const core::Mat4& colours);

}  // namespace kamata::host
