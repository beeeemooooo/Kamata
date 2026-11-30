#pragma once
// The command stream's ray-tracing record (K9 RT1, docs/status/k9/rt1.md): the instances of the frame's top-level acceleration structure, as plain data. Made from the scene's facts by `addRayTracingInstances`
// (rt_frame.h), carried in `CommandStream::rayTracing`, hashed only when `on`, read by the ray-tracing builder (render/raytrace).
#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "core/vec4.h"
#include "render/frontend/settings.h"

namespace kamata::render {

class RtCourseOccluder;

// What the ray-traced world is built with: on when either ray-tracing setting is (`rtOptionsOf`).
struct RtOptions {
  bool enabled = false;
  unsigned carLevels = 1;   // the levels of detail of a car that get structures: 1 is the nearest only (a car's instances then use it whatever its level), up to `assets::geometry::kCarLodLevels`
  bool shadows = false;      // the ray-traced sun shadows and local lights (RT2)
  bool reflections = false;  // the ray-traced reflections (RT3)
};
inline RtOptions rtOptionsOf(const Settings& settings) {
  return {settings.rayShadows || settings.rayReflections, 1, settings.rayShadows, settings.rayReflections};
}

// What a race scene's load decided beyond the options, and the one thing its frames settle (K9 RT2), carried by the scene's frame builder and given to every frame of it: the course's triangles on the CPU for the per-car
// "does the course block the sun" test; whether the course is a lit one (a night variant: it has street lamps, its light is the local lights and there is no sun); and **the sun, fixed for the whole race**: the game's own
// light chosen once, by the first frame that is outside a tunnel and has a light of a direction (`chooseRtSun`), and never chosen again, so the shadows do not swing with the car's place on the course. A frame builder
// is the one writer (it builds the scene's frames one after the other).
struct RtSceneState {
  std::shared_ptr<const RtCourseOccluder> occluder;
  bool litCourse = false;
  bool sunChosen = false;
  core::Vec4 sun;
};

enum class RtKind : std::uint8_t { Course, Car, Prop, Scenery };

// One instance of the frame: what it is (`kind`, `object`, `part`: the course 0 and 0; a car's index and the slot of its frame, `detail::transformSlot`; a prop's part number and 0; a scenery object's type and its part),
// the level of detail of a car's structures it uses, and where it is: the game's row matrix of the object in this frame.
//
// RT3 (reflections on): `lit` is the index in `CommandStream::constants` of the light the object's hit is shaded with (a car's own, a scenery part's, the frame's for a prop; none for the course), and `tints` the object's table
// colours as the bytes the game's tables hold (red, green, blue, and the alpha over 128), indexed by block type minus 10: what a hit on a block of types 10 to 16 is tinted with.
constexpr std::uint32_t kRtNoLit = 0xFFFFFFFFu;
constexpr std::size_t kRtTintCount = 7;
struct RtInstance {
  RtKind kind = RtKind::Course;
  std::uint16_t object = 0;
  std::uint16_t part = 0;
  std::uint8_t level = 0;
  core::Mat4 world;
  std::uint32_t lit = kRtNoLit;
  std::array<core::Vec4, kRtTintCount> tints{};
  std::uint16_t unique = 0;   // RT3: what tells two objects of one type apart (a scenery object's pool slot); in the high half of the info's object word
};

// The owner word of a draw's lit constants (`LitConstants::rtOwner`): the object a reflecting surface is, which its mirror rays do not hit. A car is its whole self (the instance's `object`), a scenery object's part
// its pool slot (`RtInstance::unique`, so two objects of one type are two) and part. 0: none (the course, the menus' models).
constexpr std::uint32_t rtOwnerOf(RtKind kind, std::uint16_t object, std::uint16_t part) {
  return (static_cast<std::uint32_t>(kind) << 30) | (static_cast<std::uint32_t>(part & 0x3FFFu) << 16) | object;
}

// One local light (K9 RT2 part 2; Kamata's addition, rt_light_values.h): a point (`cosOuter` -2) or a spot (a unit `direction`, full strength inside `cosInner`, none outside `cosOuter`) with `colour` already scaled by its
// strength and the game's on/off level. 48 bytes, the layout the GPU reads (`rt_lights.hlsl`).
struct RtLight {
  float position[3] = {};
  float range = 0.0f;
  float direction[3] = {};
  float cosOuter = -2.0f;
  float colour[3] = {};
  float cosInner = -2.0f;
};
static_assert(sizeof(RtLight) == 48);

// `on` false: nothing was asked for, the record is empty and not hashed.
struct RayTracingFrame {
  bool on = false;
  std::vector<RtInstance> instances;
  bool shadows = false, reflections = false;   // the passes the frame draws (`RtOptions`); hashed with the record
  // RT2: the sun the shadow pass casts towards (the game's own light, `chooseRtSun`): unit length, in the world, pointing at the sun. `sunOn` false: no sun this frame (a tunnel, lights of zero), no shadow pass.
  bool sunOn = false;
  core::Vec4 sun;
  // RT3: the materials the animated chains change this frame (`SceneAnimation::choose`): a hit reads a geometry row's base material and takes the one named here (base, then what the frame draws it as); only those that differ.
  std::vector<std::pair<std::uint32_t, std::uint32_t>> animatedMaterials;
  std::vector<RtLight> lights;   // RT2 part 2: the frame's local lights (at most `kRtMaxLights`), with shadows on; empty when none is on
};

}  // namespace kamata::render
