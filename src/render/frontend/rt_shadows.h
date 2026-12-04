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
bool chooseRtSun(const CommandStream& stream, core::Vec4& sun, core::Vec4* sunColour = nullptr);

// The frame's default light (`buildFrame`, a viewer with no light): its direction (before normalising) and level; the one place the two numbers live.
inline constexpr core::Vec4 kFrameDefaultLightDirection = {0.3f, -0.8f, 0.5f, 0.0f};
inline constexpr float kFrameDefaultLightLevel = 0.6f;

// The same rule over a viewer's light facts (RT lighting, L2a: the sun at load, before any frame; `fillLight`'s frame light of those facts, the default light when they hold none). `sunColour` (optional) gets the chosen
// light's colour (1.0 is the game's byte 0x80).
bool chooseRtSunOfLight(const view::LightFacts& light, core::Vec4& sun, core::Vec4* sunColour = nullptr);

// Whether the camera's car is in a tunnel (the first car body's environment is the tunnel's strips).
bool rtInTunnel(const CommandStream& stream);

// With shadows on (`options.shadows`): **the sun is fixed per race** (`RtSceneState::sun`, chosen by the first frame with a sun outside a tunnel, from the game's own light by `chooseRtSun`, kept), there is none on a
// lit course (a night variant: its light is the local lights) and none in a tunnel. With a sun: sets `stream.rayTracing.sun` and removes the volume draws of the cars the course does not block; otherwise leaves the
// stream as it is. Shadows on with no state or no occluder is a contract violation (the load decided them together).
void addRaySunShadows(CommandStream& stream, const RtOptions& options, RtSceneState* state);

// RT lighting L3 (docs/status/rt/l3.md): the objects' light is Kamata's, not the game's four directional lights. Every lit constants entry of the stream (cars, scenery parts, the props') gets the one sun of the frame
// (`stream.rayTracing.sun`, the lowered sun the bake uses) as its only directional light, in the bake's sun colour times the bake's exposure, and a flat ambient only a mirror ray's hit reads (the object shader's own
// ambient is the probe, its sun's shadow and its lamps);
// with no sun this frame (a lit course, a tunnel) it has no directional light. Only with `options.rtLighting` and a bake; otherwise nothing changes.
void addRtObjectLight(CommandStream& stream, const RtOptions& options);

}  // namespace kamata::render
