#pragma once
// KAMATA'S VALUES, NOT THE GAME'S (RT plan piece M3, docs/status/rt/m3.md; plan section 0 decision 3 and rule R-3): what each material class is made of, for the ray-traced lighting. The game's textures carry colour
// and nothing else; the game has no roughness, metalness or emission. Kamata assigns a class to each texture (render/frontend/material_table.h, from the game's own signals and Kamata's labels) and these are the numbers
// that class means. They are plain, physically plausible values chosen for the class, not measured from the game, and they are the owner's to change. Nothing here is read by the default look.
//
//   albedo     where the surface colour comes from: the texture alone, or the texture times the draw's tint (a car's paint takes its colour from the car's table).
//   roughness  0 (a mirror) to 1 (fully diffuse) of the microfacet lobe.
//   metalness  0 (a dielectric) to 1 (a metal: the albedo is the reflectance and there is no diffuse term).
//   f0         the reflectance at normal incidence of the dielectric part (0.04 is the usual non-metal; water 0.02).
//   emissive   a multiple of the albedo that the surface gives out on its own (0: none).
//   casts      whether the class blocks light (a shadow ray stops at it).
//   receives   whether a shadow falls on it (a sky or a glow has none).
//
// `Mixed` (an atlas: many materials on one picture) and the fallback (a key with no class) take the values of concrete: a dull dielectric is the least wrong guess, and the debug view (`--rt-debug materials`) shows
// which surfaces are guesses.
#include "render/frontend/material_signals.h"

namespace kamata::render {

enum class AlbedoSource : unsigned char { Texture, TextureTimesTint };

struct MaterialValues {
  AlbedoSource albedo;
  float roughness;
  float metalness;
  float f0;
  float emissive;
  bool casts;
  bool receives;
};

// The values of a class. A switch with no default, so that a new class is a warning here until it has values.
constexpr MaterialValues valuesOf(MaterialClass c) {
  switch (c) {
    case MaterialClass::Asphalt: return {AlbedoSource::Texture, 0.85f, 0.0f, 0.04f, 0.0f, true, true};         // worn road surface: rough, dark, a little sheen
    case MaterialClass::RoadPaint: return {AlbedoSource::Texture, 0.60f, 0.0f, 0.04f, 0.0f, true, true};       // lane markings and kerb stripes: smoother than the asphalt under them
    case MaterialClass::Concrete: return {AlbedoSource::Texture, 0.90f, 0.0f, 0.04f, 0.0f, true, true};        // walls, barriers, pavements: dull
    case MaterialClass::MetalPainted: return {AlbedoSource::TextureTimesTint, 0.30f, 0.5f, 0.05f, 0.0f, true, true};   // car paint and painted steel: glossy, half metallic flake
    case MaterialClass::MetalBare: return {AlbedoSource::Texture, 0.35f, 1.0f, 0.04f, 0.0f, true, true};       // exposed steel, pipes, rails: a metal (its albedo is its reflectance)
    case MaterialClass::Glass: return {AlbedoSource::Texture, 0.05f, 0.0f, 0.04f, 0.0f, false, false};         // windows: smooth, lets light through (no shadow), shows reflections instead of a shadow
    case MaterialClass::Foliage: return {AlbedoSource::Texture, 0.80f, 0.0f, 0.04f, 0.0f, true, true};         // trees, hedges (the alpha test decides the leaves' shape)
    case MaterialClass::RockSoil: return {AlbedoSource::Texture, 0.95f, 0.0f, 0.04f, 0.0f, true, true};        // cliffs, banks, gravel
    case MaterialClass::Grass: return {AlbedoSource::Texture, 0.90f, 0.0f, 0.04f, 0.0f, true, true};
    case MaterialClass::Water: return {AlbedoSource::Texture, 0.05f, 0.0f, 0.02f, 0.0f, false, true};          // a calm surface: smooth, it receives shadows but throws none of its own
    case MaterialClass::Signage: return {AlbedoSource::Texture, 0.50f, 0.0f, 0.04f, 0.0f, true, true};         // printed boards and banners: a semi-gloss coating
    case MaterialClass::Cloth: return {AlbedoSource::Texture, 0.95f, 0.0f, 0.04f, 0.0f, true, true};           // flags, awnings, seats
    case MaterialClass::Emissive: return {AlbedoSource::Texture, 0.50f, 0.0f, 0.04f, 1.0f, false, false};      // lamps, glares, lit strips: gives out its own colour at full strength and blocks nothing
    case MaterialClass::Sky: return {AlbedoSource::Texture, 1.00f, 0.0f, 0.04f, 1.0f, false, false};           // the sky dome: its own light, no shadow either way
    case MaterialClass::Mixed: break;
  }
  return {AlbedoSource::Texture, 0.90f, 0.0f, 0.04f, 0.0f, true, true};   // Mixed and the fallback: concrete-like
}

// The values of a texture with no class (`ClassSource::Fallback`).
constexpr MaterialValues kFallbackValues = valuesOf(MaterialClass::Mixed);

}  // namespace kamata::render
