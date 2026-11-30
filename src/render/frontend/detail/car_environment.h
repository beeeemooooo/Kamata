#pragma once
// A car's constants (internal to the frontend): its light and, for the environment pass, the matrix that turns a surface's normal into the direction the reflection map is read at, and the map's parameters,
// from the camera and the car's facts (docs/formats/ENV_MAP.md 3; docs/status/k3b-cars.md 9). The matrix is the identity turned about y by minus the yaw of the car's place in the camera's view (`0x222890`: atan2(x, z) with z held above 0) and then a quarter turn about x; it was checked against the original's own matrices by `tools/study/menv_check.py`.
// The menus make it another way (`0x222960`: the view matrix turned about y by minus the yaw, no quarter turn; docs/formats/MENU_REFLECTION.md 3).
#include "render/frontend/command_stream.h"
#include "render/frontend/scene.h"
#include "view/view_facts.h"

namespace kamata::render::detail {

// Which way the environment pass's matrix is made: the race's M610 (`0x222890`), the menus' cars' (`0x222960`: the view turned about y by minus the yaw), or the view matrix alone (`0x2227A0`, the menus' engine
// models, which `0x266E00` sets up: docs/formats/MENU_REFLECTION.md 3; the rows act on world-space normals, so the game's "model rotation times view" is the view alone here and the draw's place is not read).
enum class EnvironmentMatrix : std::uint8_t { Race, Menu, View };

// The constants of one car drawn at `pose` (the car's own, or a menu's mirrored copy of it): its light (the frame's when the car's facts carry none) and, when its `reflection.mode` is not `None`, M610's rows and the map's
// parameters (the angle, the fade over 128, the offsets in texels) with the scene's pictures. Modes `Sky` and `Menu` read one picture as it is (`kSceneryEnvironmentMode`): the sky, or the menus' cars' map (the caller checks
// `pictures.hasMenu` first); mode `Menu` makes the matrix the menus' way.
LitConstants carConstantsOf(const view::CameraFacts& camera, const view::CarFacts& car, const core::Mat4& pose, const SceneReflection& pictures, const FrameConstants& frame);

// The constants of one part of a scenery object (docs/behaviour/scenery-objects.md 6) or of a menu engine (docs/formats/MENU_REFLECTION.md): the light (the frame's when it carries none) and the environment pass's matrix
// made from the part's own place `pose` (the game calls `0x222890` with each part's matrix as the car's pass does) the `matrix` way, with the picture `map` alone as the map (`kSceneryEnvironmentMode`): the sky for a scenery
// object, the menus' engines' map for an engine. The base pass of the part ignores the environment fields.
LitConstants sceneryConstantsOf(const view::CameraFacts& camera, const view::LightFacts& light, const core::Mat4& pose, TextureId map, const FrameConstants& frame, EnvironmentMatrix matrix);

// The constants of a draw lit by the frame's light with no reflection: what a car without a light of its own gets, and the props.
LitConstants frameLitConstants(const FrameConstants& frame);

// The turntable sweep's constants (docs/behaviour/menus/status_report.md, "The turntable sweep"): rows 0 and 1 the first two columns of the second matrix `sweep` (a point is a row: the coordinate is (world . row0, world . row1) + 0.5).
LitConstants turntableSweepConstants(const core::Mat4& sweep);

// The turntable sweep's material (`0x222D08`'s state): TEX0 decal with the texel's alpha (the picture's texels are black), CLAMP both ways, TEX1 0x60 (linear), ALPHA 0x44 (`(Cs - Cd) As + Cd`: the destination becomes
// Cd (1 - As)), depth greater or equal. The run's TEST 0x5140D (alpha greater than 0x40, a failing pixel still writes its colour) writes the colour of every pixel either way, and only its depth write differs; no 3D draw
// follows the run, so the alpha test is left off and the depth is not written. The picture's alpha is not written either: the dissolve's over pass reads it. Not fogged.
Material turntableSweepMaterial(TextureId picture);

}  // namespace kamata::render::detail
