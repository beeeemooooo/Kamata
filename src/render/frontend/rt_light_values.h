#pragma once
// KAMATA'S ADDITIONS, NOT THE GAME'S (K9 RT2 part 2, docs/status/k9/rt2-lights.md, docs/behaviour/render-ray-tracing.md): every number that shapes the ray-traced local lights, in one place.
//
// The game has no light that lights a surface but its directional ones: its lamps are additive pictures at a place, and its course is baked vertex colour. What the game does give is **where** a lamp is and **whether it is
// on** (a street lamp's world position and colour; a car's headlight and rear-light places and their on/off levels). Kamata adds a light there (a spot for a headlight, a point for the rest), a contribution to the
// surfaces near it that multiplies the picture (so the surface's own baked colour is kept and a dark surface stays dark), and a shadow that removes that contribution where something stands between the surface and the light.
// Where the game has the lamp off (level 0), or has no lamp, there is no light. Distances are the game's world units (a car is about 110 long; a lamp post about 190 high). These values were chosen by looking at night
// course 12, a lit course and a tunnel, and are the owner's to change. 2026-11-27: the owner chose "2x": strength and reach both doubled from the first values (strength 0.9, 0.8, 0.9; range 1400, 220, 520); These are the shipped values; there is no scale knob.
namespace kamata::render {

// Headlights (the car's glow lamps, `view::GlowFacts`): a spot along the car's heading.
inline constexpr float kHeadlightRange = 2800.0f;      // how far it reaches; the light falls off with the square of what is left of it
inline constexpr float kHeadlightInnerCos = 0.94f;      // full strength inside this cone (about 20 degrees off the heading)
inline constexpr float kHeadlightOuterCos = 0.80f;      // none outside this one (about 37 degrees)
inline constexpr float kHeadlightStrength = 1.8f;      // the factor the picture is brightened by, at the lamp, in white, at level 255

// Rear lights (the car's trail ribbons of channels 1 and 2, `SceneTrailRibbon`): a small point light, red from the ribbon's own colour.
inline constexpr float kRearLightRange = 440.0f;
inline constexpr float kRearLightStrength = 1.6f;

// Street lamps (the lit courses' glow points, `SceneLamp`): a point light in the lamp's own colour.
inline constexpr float kStreetLampRange = 1040.0f;
inline constexpr float kStreetLampStrength = 1.8f;
inline constexpr unsigned kStreetLamps = 12;            // the nearest this many lamps to the camera, of the listed blocks, are lights
inline constexpr float kStreetLampCullDistance = 3000.0f;   // a lamp farther than this from the camera is not one

// The record's room and the pass's: the most lights a frame holds, and the most that one pixel is lit (and shadow-tested) by (the strongest at that pixel: the cost is one ray each).
inline constexpr unsigned kRtMaxLights = 96;
inline constexpr unsigned kRtLightsPerPixel = 3;
// The shadow ray of a light stops this short of it, so that a lamp inside its own car's body or on its post does not shadow the surfaces beside it.
inline constexpr float kRtLightClearance = 24.0f;
// Surfaces turned away from a light (n.L below this) get none of it.
inline constexpr float kRtLightMinFacing = 0.05f;

}  // namespace kamata::render
