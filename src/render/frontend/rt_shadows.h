#pragma once
// RT2's frame-side half of the ray-traced sun shadow (docs/status/k9/rt2.md): which light is the sun, whether the frame has one, and which of the game's stencil shadow volumes the ray-traced shadow replaces.
//
// **The sun is the game's own light**, invented by nothing: the game has no single sun (each car is lit by up to three directional lights taken from the course's light matrices where it is), so the pass takes the frame's
// light (`FrameConstants::lightDirection`, the one a car with no light of its own uses) and of its lights the one with the most colour; a light of no direction (the game's lights of a shaded zone are zero) is skipped, and
// when the frame's own are all skipped the cars' own constants are searched. No light: no sun, no shadow pass, the game's volumes stay. In a tunnel (the camera car's environment mode 1: `kTunnelEnvironmentMode`) the sun does
// not reach, the same.
//
// **The volume** (the game's shadow: a prism under each car, extruded straight down, black at alpha 0x40, so a shadowed pixel keeps half its colour) is replaced by the ray-traced shadow for a car whose way to the sun is
// clear of the course, and **kept** for a car the course blocks (under a bridge, an overpass, a tunnel's mouth): there the ray-traced pass darkens nothing (the closest hit is the course, which never darkens itself) and
// the game's volume is the only shadow. The test is one ray, from a point `kRtCarCentreLift` above the volume's contact plane at the car's place, towards the sun, against the course's triangles on the CPU
// (`RtCourseOccluder`); the volume's draws of a car whose ray is blocked stay in the stream, the others are removed. Made in the frame builder, so it is in the stream and its hash and the executor draws what it is given.
#include "core/vec4.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/rt_record.h"

namespace kamata::render {

inline constexpr float kRtSunRayLength = 60000.0f;   // how far the course is looked for between a car and the sun, in the game's world units
inline constexpr float kRtCarCentreLift = 12.0f;     // the car-side ray starts this far above the volume's contact plane (the world's y is down: it is `-y`)

// The frame's sun (unit length, pointing at it); false when the frame has none.
bool chooseRtSun(const CommandStream& stream, core::Vec4& sun);

// Whether the camera's car is in a tunnel (the first car body's environment is the tunnel's strips).
bool rtInTunnel(const CommandStream& stream);

// With shadows on (`options.shadows`): **the sun is fixed per race** (`RtSceneState::sun`, chosen by the first frame with a sun outside a tunnel, from the game's own light by `chooseRtSun`, kept), there is none on a
// lit course (a night variant: its light is the local lights) and none in a tunnel. With a sun: sets `stream.rayTracing.sun` and removes the volume draws of the cars the course does not block; otherwise leaves the
// stream as it is. Shadows on with no state or no occluder is a contract violation (the load decided them together).
void addRaySunShadows(CommandStream& stream, const RtOptions& options, RtSceneState* state);

}  // namespace kamata::render
