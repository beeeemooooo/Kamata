#pragma once
// KAMATA'S VALUES, NOT THE GAME'S (RT plan piece L2a, docs/status/rt/l2a.md; plan section 0 decisions 2 and 5, rules R-1 and R-3): every number that shapes the load-time bake of the course's light ("RT lighting"), in one place.
//
// The game's course is baked into vertex colours that cannot be split into a tint and a light (docs/status/rt/l1.md), so RT lighting takes tint = 1: the course's albedo is the texture alone times a class factor below, and ALL
// the light on it is Kamata's, computed once at race load per vertex and per side (the course's strips alternate their winding, so no side of a face is "the front"): the game's sun (`chooseRtSun`: its direction and colour,
// not a Kamata sun) with a shadow ray, the sky as a hemisphere ambient with its visibility, and every street lamp of the game's data in range. No bounce and no emissive surface yet (L2b). The look is the owner's to change.
//
// What stays the game's: the sun's direction and colour, the lamps' places and colours, the fog and the sky. What is Kamata's: everything below.
#include "render/frontend/material_signals.h"
// (the K9 local-light values were removed at L4: the cars' lights have their own block below)

namespace kamata::render {

// ---- the normals ----
// Faces of one position whose normals (as lines: the sign of a strip's face is not known) are within this angle of a group's belong to one smoothing group. 40 degrees: L1 (docs/status/rt/l1.md) found about half of all positions
// split at 30 and at 45 alike (the course is hard-edged: a road meets a wall at 90), so the angle hardly matters; 40 keeps a banked kerb and a rounded barrier smooth and splits a wall from a floor.
inline constexpr float kRtCreaseCosine = 0.76604444f;   // cos 40 degrees

// ---- the bake ----
inline constexpr unsigned kRtBakeSkySamples = 128;      // cosine-weighted rays per vertex and side against the course, for the sky's visibility
inline constexpr float kRtBakeExposure = 1.15f;          // the baked light times this is what the picture is multiplied by (the albedo is the texture times its class factor)
inline constexpr float kRtBakeRayBias = 2.0f;           // a bake ray starts this far (world units) off the vertex along the side's normal
inline constexpr float kRtBakeRayLength = 60000.0f;     // how far the sun's and the sky's rays look (the sun's is `kRtSunRayLength`)

// The sun: the game's own light colour (its sum over the three of `LitConstants::lightColour`, 1.0 is the game's byte 0x80) times this.
// The game's lights are small (the course's sun is 0.27 of the byte 0x80 on g0s0: the game's course carries its light in vertex colours and its cars add an ambient of 0.45 to them), so the sun is scaled up.
inline constexpr float kRtSunStrength = 2.6f;
// L2b: the game's sun on the day courses is nearly overhead (g0s0: 80 degrees up), so a vertical wall gets almost none of it, while the game paints its sunlit buildings warm and bright. The BAKE (not the frames' car-shadow pass,
// which keeps the game's direction until L3) lowers a sun steeper than this to this elevation, keeping its azimuth: Kamata's look choice, a departure from rule R-3's "the game's sun" in direction only (its colour stays the game's).
inline constexpr float kRtSunMaxElevationSin = 0.707f;   // sin 45 degrees
inline constexpr float kRtSunMaxElevationCos = 0.707f;
static_assert(kRtSunMaxElevationSin * kRtSunMaxElevationSin + kRtSunMaxElevationCos * kRtSunMaxElevationCos > 0.999f && kRtSunMaxElevationSin * kRtSunMaxElevationSin + kRtSunMaxElevationCos * kRtSunMaxElevationCos < 1.001f, "the two are one angle's sine and cosine");
// L2b: the sun is warmed (the game's course sun is grey on g0s0; its buildings are warm where lit): the colour is multiplied per channel by this.
inline constexpr float kRtSunDesaturation = 0.7f;   // owner, 2026-12-01 ("too strong yellow in the morning / mid day"): the game's sun colour moves this far towards the grey of its luminance before the strength and the warmth (0: the game's)
inline constexpr float kRtSunWarmth[3] = {1.12f, 1.00f, 0.84f};
// The hemisphere ambient: the sky colour is the average of the upper half of the game's sky picture times this, but not below the floor (a night sky picture is black); the ground colour (what a downward-facing side sees)
// is Kamata's, darker and warmer.
inline constexpr float kRtSkyAmbientStrength = 5.0f;
// L2c: the hemisphere's mix of ground and sky is shifted by this towards the sky (0: the horizon is half way): a vertical face sees the sky half the way up, so with no shift it is starved of sky colour.
inline constexpr float kRtHemisphereHorizonBias = 0.2f;
// L2c: the vertical-face fill, on courses with a sun: a light every side gets times (1 - n.y^2), so a wall (n.y 0) gets all of it and a floor none. The game's facades are bright whichever way they face; ambient, sun and bounce leave them at a third.
inline constexpr float kRtVerticalFill[3] = {0.56f, 0.54f, 0.50f};
// L2c, a variant and not the default (0): the share of the game's own vertex colour kept as a multiplier on the light, on courses with a sun (its baked shade where something really occludes). 0.25 darkens a road the game bakes dark.
inline constexpr float kRtGameColourShare = 0.0f;
// L2b: the picture's average is pushed away from its own grey by this factor before the strength (the game's sky is a saturated blue; an average washes it out).
inline constexpr float kRtSkySaturation = 0.5f;
inline constexpr float kRtSkyAmbientFloor[3] = {0.08f, 0.085f, 0.12f};
inline constexpr float kRtGroundAmbient[3] = {0.10f, 0.08f, 0.055f};
// The world's up is -y (y is down); a side's ambient is the mix of the ground and the sky colours by how far its normal points up (`0.5 - 0.5 n.y`... see rt_bake.hlsl).

// One bounce (L2b): a second pass; `kRtBounceSamples` cosine-weighted rays per side, each that hits the course adds the hit's first-pass light (interpolated, the side facing the ray) times the hit material's albedo
// (its texture's mean colour, taken once at load from a coarse sample, times its class factor), averaged and times this. It replaces L2a's flat stand-in.
inline constexpr unsigned kRtBounceSamples = 48;
inline constexpr float kRtBounceStrength = 1.3f;   // (the bounce was exposed twice at first, 1.15 squared; this keeps the tuned look with the exposure applied once)
inline constexpr float kRtBounceUntexturedAlbedo = 0.30f;   // a material with no texture (the vertex colour alone) bounces this grey

// The tunnels' light strips (L2b; the blinking strips, `SceneBlockLamps::strips`, about 630 triangles a course) as area emitters: each triangle is an emitter in its texture's mean colour (the game's strip picture) times this
// strength, sampled at a deterministic point of the triangle (a hash of the vertex, the side and the emitter), reach (1 - d / range)^2 x n.L, one visibility ray.
inline constexpr float kRtEmitterStrength = 1.6f;
inline constexpr float kRtEmitterRange = 700.0f;
inline constexpr float kRtEmitterClearance = 4.0f;

// Street lamps: K9 tuned them as a multiplier of a dark baked colour; added to a texture's own light they are far too strong (the spike's (b): mean 122 against the game's 36), so they started at 0.3 of K9's (the spike's (b2)).
// With the course's occlusion (the overpasses' shade) and the class factor on the albedo that was too dark on g5s2 (the road under the lamps was near black), so this is 0.6.
inline constexpr float kRtLampStrengthScale = 0.6f;
inline constexpr float kRtLampStrengthK9 = 1.8f;                 // (the strength K9's street lamps had; L4 removed those lights, the number stays as the base of the baked lamps' strength)
inline constexpr float kRtLampStrength = kRtLampStrengthScale * kRtLampStrengthK9;
inline constexpr float kRtLampRange = 1040.0f;                   // the game's lamp has no reach in its data: K9's, 1040
inline constexpr float kRtLampClearance = 24.0f;                 // a visibility ray stops this short of the lamp head (K9's 24)
inline constexpr float kRtLampGridCell = kRtLampRange;           // the uniform grid's cell: a vertex looks in the 3 x 3 x 3 cells around it
// Owner, 2026-12-01 ("yellow track lights in open air are too strong, in real life they wouldn't tint so much"): the street lamps' colour (the game's) moves this far towards the grey of its own luminance (0: the game's
// colour, 1: white) before the strength; the baked lamp term and the objects' lamps both use it. The tunnels' strip emitters are not changed.
inline constexpr float kRtLampDesaturation = 0.0f;
// Owner, 2026-12-01 ("cars are a bit too reflective, mirror like"), RT lighting only: the weight of a car's reflection (the environment pass's, ray-traced or the game's map) at a head-on view; it rises to 1 at grazing
// angles (Fresnel, power 5, in the shader) to `kRtCarFresnelCeiling`. It travels in the objects' lit constants (`ambient.w`). (Both rise to 1 in a tunnel.)
// Owner, same day ("car sheen is a bit too high, some look almost white at points"; "full sheen I've seen outside the tunnel"): head-on 0.70 -> 0.45, the Fresnel ceiling 1 -> 0.70. The cause (docs/status/rt/car-sheen.md):
// the lit paint (probe + sun) was already 1.4-1.5x the game's whole car on the sunlit shots of the s1 courses and the reflection pass adds to it (its weight times the same light), so the sunlit side summed past 1. So a car's
// probe light is multiplied by `kRtCarProbeOpenScale` in the open (1 in a tunnel, by the probe's tunnelness), its sun by `kRtCarSunScale` (the frontend, `addRtObjectLight`; props, scenery and the course keep theirs), and its
// lit paint (its own pass) and its reflection (the environment pass, added on top) each go through a soft shoulder on their brightest channel (unchanged up to the knee, then towards the ceiling; the colour is kept).
// The stronger variant: scale 0.35, Fresnel ceiling 0.60, probe 0.70, sun 0.35, paint 0.62 / 0.76, reflection 0.24 / 0.32.
inline constexpr float kRtCarReflectionScale = 0.45f;
inline constexpr float kRtObjectReflectionScale = 0.70f;   // a scenery object's environment pass keeps rt/feature's weight (the car scales are for cars only; the Fresnel ceiling is gated by the owner in the shader)
inline constexpr float kRtCarFresnelCeiling = 0.70f;
inline constexpr float kRtCarProbeOpenScale = 0.80f;
inline constexpr float kRtCarSunScale = 0.45f;
inline constexpr float kRtCarPaintKnee = 0.70f;
inline constexpr float kRtCarPaintCeiling = 0.82f;
inline constexpr float kRtCarReflectionKnee = 0.30f;
inline constexpr float kRtCarReflectionCeiling = 0.40f;
static_assert(kRtCarPaintKnee < kRtCarPaintCeiling && kRtCarReflectionKnee < kRtCarReflectionCeiling, "a shoulder needs room above its knee");
static_assert(kRtCarReflectionScale <= kRtCarFresnelCeiling, "the Fresnel rise never lowers a car's reflection weight");
// Surfaces turned away from a light (n.L at or below this) get none of it: the bake's lamps, the per-frame lights and the lamp shadows (rt_layout.h `RT_LIGHT_MIN_FACING`, checked by the executor).
inline constexpr float kRtLightMinFacing = 0.05f;

// Where a vertex gets less light than this (a tunnel: no lamp position, no sky) the light blends towards the game's own vertex colour times `kRtFallbackGameFactor` (a weight that rises smoothly from 0 at the vertex's
// light of 0 to 1 at this luminance, so neighbouring vertices never switch). The textures come out as the game painted them for the dark.
inline constexpr float kRtFallbackLight = 0.10f;
inline constexpr float kRtFallbackGameFactor = 1.6f;   // (the draw multiplies by the class factor, near 0.55, after: 1.6 x 0.55 is about 0.9 of the game's colour)

// ---- the objects (L3, docs/status/rt/l3.md): cars, props and scenery objects under RT lighting ----
// An object is lit by Kamata's own terms, not the game's four directional lights: a probe (an ambient cube of the light that reaches its centre), the one sun with a shadow ray, and its nearest street lamps. The class factor
// of the material's texture is the albedo's, as on the course.
inline constexpr unsigned kRtProbeRays = 48;               // directions a probe traces from an object's centre, against the course (a fixed hashed set, the same for every object, made on the CPU)
inline constexpr float kRtProbeLift = 14.0f;                // a probe starts this far above the object's origin (the world's y is down: it is `-y`): a car's centre is a little above its contact plane
inline constexpr float kRtProbeStrength = 1.0f;             // the ambient cube's light times this (the course's ambient is the same mean of the hemisphere's rays, exposure applied once)
inline constexpr float kRtProbeFillScale = 0.5f;            // the course's vertical-face fill (`kRtVerticalFill`) is added to a probe's four horizontal faces times this: with the whole of it a car ended 14 % brighter than the game's on g1s0 (a car is lit by the sky below it as well)
inline constexpr unsigned kRtProbeLamps = 4;               // the nearest street lamps of an object, each lighting it analytically (reach x n.L x colour), with no shadow ray
inline constexpr float kRtObjectSunBias = 3.0f;             // an object pixel's sun ray starts this far along the surface's geometric normal (world units) ...
inline constexpr float kRtObjectSunBiasPerDistance = 0.0005f;   // ... and this much more per unit of distance from the camera
inline constexpr float kRtObjectHitAmbient = 0.6f;          // what a mirror ray sees of an object is lit by its sun term and this grey (the object's own light is the probe's, which a reflection cannot read)

// ---- the cars' lights (L4, docs/status/rt/l4.md): the only per-frame local lights under RT lighting ----
// KAMATA'S, NOT THE GAME'S. The game has no light that lights a surface but its directional ones; what it gives is WHERE a car's lamp is and WHETHER it is on (a headlight's glow lamp and level, a rear light's trail ribbon and
// level). Kamata adds a light there, and under RT lighting it ADDS to the light: the picture is albedo x (the baked or probed light + the cars' lights), computed in the course's and the objects' pixel shaders (not a
// multiplier on the finished picture, as K9's local lights were; those are gone with `lighting = game`). A light's colour is already multiplied by its strength, the game's level and the bake's exposure, so that
// it is in the units of the baked light. Distances are the game's world units (a car is about 110 long).
inline constexpr float kRtHeadlightRange = 2800.0f;      // how far a headlight reaches; it falls off with the square of what is left of it
inline constexpr float kRtHeadlightInnerCos = 0.94f;      // full strength inside this cone (about 20 degrees off the heading)
inline constexpr float kRtHeadlightOuterCos = 0.80f;      // none outside this one (about 37 degrees)
inline constexpr float kRtHeadlightStrength = 1.6f;       // white, at level 255, at the lamp
inline constexpr float kRtRearLightRange = 440.0f;        // a small point light in the trail ribbon's own colour
inline constexpr float kRtRearLightStrength = 1.4f;
inline constexpr unsigned kRtMaxCarLights = 96;           // the most lights a frame holds (the record, the GPU buffer and the shaders' loop)
inline constexpr unsigned kRtCarLightsPerPixel = 2;       // the strongest this many lights at a pixel get a shadow ray; fewer reach it the same way (the shaders' `RT_CAR_LIGHTS_PER_PIXEL`)
inline constexpr float kRtCarLightMinWeight = 0.02f;      // a light whose reach x n.L x brightness at a pixel is under this is not seen and costs no ray
inline constexpr float kRtCarLightClearance = 24.0f;      // a shadow ray stops this short of its light, so a lamp inside its own car's body does not shadow the surfaces beside it
inline constexpr float kRtCarLightBias = 1.5f;            // a shadow ray starts this far along the surface's normal ...
inline constexpr float kRtCarLightBiasPerDistance = 0.0005f;   // ... and this much more per unit of distance from the camera
// Street lamps' shadows from objects (L4): the course's baked lamp light has the course's occlusion only. At a course pixel the strongest `kRtLampShadowLamps` lamps (reach x n.L x colour) get one ray against the
// objects alone (cars, props, scenery: the small structure); where an object blocks a lamp that the course did not, that lamp's analytic light is taken off the baked light, never below zero.
inline constexpr float kRtDynamicLargestFactor = 64.0f;   // the dynamic light's pass multiplies the picture by (L + D) / L, held to this: a pixel the scene lit at under 1/64 of what a car's light gives is a near-black one and gets 64 times
inline constexpr unsigned kRtLampShadowLamps = 2;
inline constexpr float kRtLampShadowMinWeight = 0.06f;    // a lamp weaker than this at a pixel is not worth a ray

// The tunnels, from the game's own data (owner, 2026-12-01: "cars are too dark in the tunnel", "make the tunnel walls warmer like the game"). The game knows its tunnels by course node: the table the cars' reflection
// mode comes from (`sim::carReflection`, mode 1 = the tunnel's strips) says which nodes are in one, and the same rule the sun's choice at load uses (`prepared_race.cpp`). The load turns it into a weight for every vertex of the
// course: the nearest course node's (within `kRtTunnelNodeReach` units of a node; none: 0), the nodes' 0 or 1 averaged over `kRtTunnelBlurNodes` nodes each side so the weight rises over the mouth, not at a seam.
// On a course with a sun the bake gives a vertex of weight w no vertical-face fill and the fallback's weight times (1 - w) (the game's own warm colour times `kRtFallbackGameFactor`, instead of the cool light the mouths'
// sky and the fill gave it). An object's probe reads the weight of the vertices its rays hit (a miss counts 0): the mean `m` gives `tunnelness` = smoothstep(low, high, m), the probe's light is multiplied by
// lerp(1, `kRtTunnelProbeGain`, tunnelness) and the car's reflection weight goes from `kRtCarReflectionScale` to 1 by it: a car driving through a mouth changes over its own positions.
inline constexpr float kRtTunnelNodeReach = 900.0f;
inline constexpr unsigned kRtTunnelBlurNodes = 6;
inline constexpr float kRtTunnelProbeLow = 0.05f;
inline constexpr float kRtTunnelProbeHigh = 0.30f;
inline constexpr float kRtTunnelProbeGain = 5.5f;

// ---- the albedo ----
// The class factor: the texture times this is the albedo (the textures are authored high-key, 1.7 to 3 times as bright as the game's finished picture, docs/status/rt/l2-spikes.md). Near 0.55 for the high-key classes.
constexpr float rtAlbedoFactorOf(MaterialClass c) {
  switch (c) {
    case MaterialClass::Asphalt: return 0.55f;
    case MaterialClass::RoadPaint: return 0.60f;
    case MaterialClass::Concrete: return 0.55f;
    case MaterialClass::MetalPainted: return 0.55f;
    case MaterialClass::MetalBare: return 0.60f;
    case MaterialClass::Glass: return 0.80f;
    case MaterialClass::Foliage: return 0.60f;
    case MaterialClass::RockSoil: return 0.60f;
    case MaterialClass::Grass: return 0.60f;
    case MaterialClass::Water: return 0.80f;
    case MaterialClass::Signage: return 0.70f;
    case MaterialClass::Cloth: return 0.70f;
    case MaterialClass::Emissive: return 1.00f;
    case MaterialClass::Sky: return 1.00f;
    case MaterialClass::Mixed: break;
  }
  return 0.55f;   // Mixed and the fallback: as concrete
}

}  // namespace kamata::render
