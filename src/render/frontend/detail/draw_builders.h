#pragma once
// The draws of each subject, appended to a command stream in a fixed order (internal to the frontend): the course and its sky, the cars and
// their shadows. Each reads the scene and the facts and nothing else.
#include "core/status.h"
#include "core/vec4.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/menu_floor_frame.h"
#include "render/frontend/detail/shadow_world.h"
#include "render/frontend/scene.h"
#include "view/cinematic_frame.h"
#include "view/view_facts.h"

namespace kamata::render::detail {

// The shadow darkens with flat black of alpha 0x40 under the blend (Cs - Cd) As/128 + Cd, which is half of the picture (docs/behaviour/car-draw-passes.md 4): the tint is black and its alpha that strength.
inline constexpr core::Vec4 kShadowTint = {0.0f, 0.0f, 0.0f, 64.0f / 128.0f};

// The listed blocks' passes 0 and 1, each from the farthest block to the nearest (the facts list them nearest first).
// Fails for a block the scene does not hold. `props` says which picture each animated patch shows (`SceneAnimation`).
core::Status addCourseDraws(CommandStream& stream, const Scene& scene, const view::CourseFacts& course, const view::PropFacts& props);

// The sky's records in the game's order (the sky pass, at the identity transform).
void addSkyDraws(CommandStream& stream, const Scene& scene, const view::PropFacts& props);

// The course's props in the props pass: each placement that draws a part on this tick (`propPartOf`), at its matrix, lit by the frame's light, the lamps' table colours from the lit state.
void addPropDraws(CommandStream& stream, const Scene& scene, const view::PropFacts& props);

// What the cars draw: for each car the picture draws (`view::carDrawn` at `widening`, `horizontalWidening` of the view's aspect) its level of detail's parts (wheels, shell, extras, underbody) in the car bodies pass and
// its shadow's volume in the shadows pass. `before` is the last frame's facts when they apply to this frame (null: no motion for any car).
core::Status addCarDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const view::ViewFacts* before, float widening);

// The car select's engines (K8 R1 part 4): the engines of `floor.models`, every part at the engine's one matrix and light, in the scenery's base pass. Fails for a slot the scene lacks.
core::Status addMenuModelDraws(CommandStream& stream, const Scene& scene, const view::CameraFacts& camera, const MenuFloorFrame& floor);

// The menus' reflections (K8 R1 part 2): each car `floor.mirrored` names, drawn again with the floor's mirror in the cars' passes, lit by the entry's light, with no shadow and no map. Fails for a car the scene does not hold.
core::Status addMirroredCarDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const MenuFloorFrame& floor);

// The status report's turntable sweep (docs/behaviour/menus/status_report.md, "The turntable sweep"): the sweep's parts of every visible car (`SceneTurntableSweep::cars`, at their frames) and of every model of `floor.models` (at the
// model's matrix), in `PassKind::TurntableSweep`, all naming one entry of constants that holds the first two columns of the second matrix `second`. A car's last-frame matrices are those of `before` as the car's own draws take
// them, so the sweep writes the motion vectors of the surface under it. Fails for a scene without the sweep or a car or model its sweep lacks.
core::Status addTurntableSweepDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const view::ViewFacts* before, const MenuFloorFrame& floor, const core::Mat4& second);

// The scenery objects (docs/behaviour/scenery-objects.md 6): for each object alive, in the facts' order (the game's: by type, then by slot), each of its parts in the scenery pass at the part's matrix with the constants of its
// light and its place, and, for a type with the environment pass, the part's environment draws in that pass. `before` is the last frame's facts when they apply (an object that was in them with the same generation has its
// last matrices as the motion's). Fails for an object of a type the scene lacks or whose part count the scene's type does not match.
core::Status addSceneryDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const view::ViewFacts* before);

// The smoke: for each particle the game draws (docs/behaviour/render-smoke.md 1), in the pool's order, its three sprites (the mask, then the two layers) as camera-facing quads of the frame's own
// geometry, in the smoke pass. Draws nothing for a camera with no pose.
core::Status addSmokeDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn);

// A lit course's lamps and glares (docs/behaviour/course-lamps.md): the halos of every lamp in view into the course-glow pass, as one draw of the frame's own geometry in screen space, and the glares that are on this tick into the
// course-halo pass, a draw to each picture. Nothing for a course with no lamps or a camera with no pose.
core::Status addLampDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn);

// The cars' light trails: each car's ribbons of the channels that are not finished, as strips through the ring's past entries (`PassKind::LightTrails`; docs/behaviour/render-trails.md 1.4). Refuses a frame whose
// ribbons need more of the frame's own geometry than it holds.
core::Status addTrailDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn);

// The cars' lamp glow (docs/behaviour/car-lamp-glow.md): for each car the picture draws (`view::carDrawn` at `widening`) whose lamps are lit and whose front faces the camera, the halo of each lamp (the star, six spikes and
// the ring) as one draw of the frame's own geometry in the lamp-glow pass. Refuses a frame whose glows need more of that geometry than it holds; nothing for a camera with no pose.
core::Status addCarGlowDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, float widening);

// The lamps of the scenery objects and the night beacon (docs/behaviour/scenery-objects.md 4.3, 4.4): each lamp that shows on this field and the beacon, as three calls of the glow each (the star, six spikes and the ring) of
// the frame's own geometry, in the lamp-glow pass, before the cars' glow (the game's order: `0x239740` runs before the cars' draws). Refuses a frame whose glows need more of that geometry than it holds; nothing for a
// camera with no pose.
core::Status addSceneryLampDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn);

// The sparks: each burst of the facts aged to its age (`view::ageBurst`), each live spark that passes the game's tests (its far end or its position inside the picture, both beyond the near limit) as its three lines, quads of
// one field line (one render pixel at least) in the sparks pass (docs/behaviour/render-sparks.md 4). Refuses a frame whose lines need more of the frame's own geometry than it holds; nothing for a camera with no pose.
// `zoom` is the screen fill's (screen_fill.h): an enlarged picture's render pixel is that much less of the scene.
core::Status addSparkDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, float zoom = 1.0f);

// The opening cinematic's particles (shots 13 and 36, `0x2A2EF0`) as sparks: the game draws them with the race's own call, so each is a spark of the head (far end), the tail (position) and the middle (near point), through the same tests and
// lines, in the same pass and through the scene's camera, so that the cars hide them (docs/behaviour/cinematic.md 4.4). Nothing for a camera with no pose.
core::Status addCinematicSparkDraws(CommandStream& stream, const Scene& scene, const view::CameraFacts& camera, const std::vector<view::CinematicParticle>& particles, float zoom = 1.0f);

}  // namespace kamata::render::detail
