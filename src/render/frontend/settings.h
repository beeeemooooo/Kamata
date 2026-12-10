#pragma once
// What the player or the host chooses that changes the picture and not the race (K3 plan 3.4): the size the frame is drawn at and the jitter.
// Settings never feed the simulation (K3 plan, decisions of 2026-11-06). Dynamic resolution (K3b) will change `renderWidth` and `renderHeight` between
// frames; the 2D layer and the output size are the executor's.
#include <cstdint>

#include "render/frontend/screen_fill.h"

namespace kamata::render {

// The anti-aliasing the player chose (K9, kamata.ini `anti_aliasing`): the own temporal resolve, DLAA or FSR's native mode. It is not a frame setting: the host passes it to the recorder and the cinematic. Whatever the
// player chose, the deterministic runs (--deterministic, --shot, --expect, the pins) are drawn with Taa.
enum class AntiAliasing : std::uint8_t { Taa, Dlaa, Fsr };

// The lighting the player chose (RT piece S, kamata.ini `lighting`): the game's own, or the ray-traced look (one look: RT_PLAN decision 5). Taken at the race's load like the K9 options; `Rt` turns the ray-traced
// shadows on and falls back to `Game` (with a line) where the device has no ray queries. Every run nobody plays has `Game` unless a command-line switch says otherwise.
enum class Lighting : std::uint8_t { Game, Rt };

struct Settings {
  std::uint32_t renderWidth = 1280;   // the size of the scene targets, in pixels (the aspect is the picture's; the vertical field of view stays the game's)
  std::uint32_t renderHeight = 720;
  bool temporal = true;               // the temporal resolve: false draws the picture the scene pass itself gives (no jitter, the resolve hands the colour on as it is; the owner's comparisons use it, 2026-11-08)
  bool jitter = true;                 // sub-pixel offsets of the projection from the frame index (the temporal upscaler's input)
  std::uint32_t jitterPhases = 8;     // the length of the jitter's cycle
  // K9's ray tracing options, off by default: they never change a frame while they are off, and a deterministic run has them off unless a command-line flag says otherwise.
  bool rayShadows = false;            // ray-traced sun shadows (kamata.ini ray_shadows, --ray-shadows)
  bool rayReflections = false;        // ray-traced reflections (kamata.ini ray_reflections, --ray-reflections)
  bool textureFiltering = false;      // the world's textures at 16x anisotropic filtering over full mip chains (kamata.ini texture_filtering, --texture-filtering; texture_filtering.h): the player's choice, on by default in the ini; a run nobody plays has it off unless the switch says so
  bool textureCompression = false;    // the scene's textures held as BC7 colour and an exact alpha (render/texture_codec, --texture-compression): half the memory; a run nobody plays has it off unless the switch says so (its pictures are pinned)
  Lighting lighting = Lighting::Game; // the lighting of the next race load (kamata.ini lighting, --rt-lighting); `Rt` implies the ray-traced shadows (`rtOptionsOf`). Read at the load: `RtOptions::rtLighting` is the decision
  ScreenFill fill;                   // the letterboxed picture enlarged to the output (screen_fill.h): the opening cinematic's in the window; none (the game's picture) for every other builder
};

// Whether the projection is jittered: only for the temporal resolve.
inline bool jittered(const Settings& settings) { return settings.temporal && settings.jitter; }

}  // namespace kamata::render
