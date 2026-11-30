#pragma once
// The frame's ray-traced local lights (K9 RT2 part 2; Kamata's addition on top of what the game has: rt_light_values.h, docs/status/k9/rt2-lights.md). Placed only where the game's data places a lamp and says it is on: the cars'
// headlights (a spot along the car's heading, where `view::GlowFacts` has them and its level is above 0), the cars' rear lights (a point at each trail ribbon of channel 1 and 2 whose level is above 0), and, on a lit course, the
// street lamps of the listed blocks nearest the camera (a point at each glow point). Tunnel lamps have no place in the game's data and are not made. Day courses have no lamps; a car's lights come only when the game has
// them on, so a day race has none until the headlights are lit.
#include "render/frontend/command_stream.h"
#include "render/frontend/scene.h"
#include "view/view_facts.h"

namespace kamata::render {

// Appends the frame's lights to `out.lights` (at most `kRtMaxLights`, in a fixed order: the cars by index, headlights then rear lights, then the street lamps nearest first). `widening` is the car draws'.
void addRayLights(RayTracingFrame& out, const CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, float widening);

}  // namespace kamata::render
