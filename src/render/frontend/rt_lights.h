#pragma once
// The frame's local lights under RT lighting (L4, docs/status/rt/l4.md; Kamata's addition on top of what the game has: the values are in rt_lighting_values.h, "the cars' lights"). Placed only where the game's data places a
// lamp and says it is on: the cars' headlights (a spot along the car's heading, where `view::GlowFacts` has them and its level is above 0) and the cars' rear lights (a point at each trail ribbon of channel 1 and 2 whose level
// is above 0). The street lamps are baked into the course's light at load (L2) and the tunnel lamps have no place in the game's data: neither is made here. A day race has no lights until a car's are lit. `lighting = game`
// has none (K9's local-lights mode was removed at L4).
#include "render/frontend/command_stream.h"
#include "render/frontend/scene.h"
#include "view/view_facts.h"

namespace kamata::render {

// Appends the frame's lights to `out.lights` (at most `kRtMaxCarLights`, in a fixed order: the cars by index, headlights then rear lights). `widening` is the car draws'.
void addRayLights(RayTracingFrame& out, const Scene& scene, const view::ViewFacts& drawn, float widening);

}  // namespace kamata::render
