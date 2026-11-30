#pragma once
// The camera's matrices (docs/behaviour/render-frontend.md 1 and 3): the game's row matrices (a point is a row), the projection reversed-Z (1 at the
// near plane, 0 at the far plane), both fields of view the game's (the horizontal one widened or narrowed for the picture's aspect, horizontal-plus), and the chip's half-pixel sample offset. Pure: the only
// trigonometry is the game's own sine and cosine (core/rotation.h), so the matrices are the same on every compiler.
#include <cstdint>

#include "core/vec4.h"
#include "render/frontend/screen_fill.h"
#include "view/view_facts.h"

namespace kamata::render {

// The convention this renderer assumes of the camera pose (view_facts.h): rows 0 and 2 are the camera's right and the direction it looks, and row 1
// is the camera's DOWN, because the game's world has y down and its matrices are rotations (a car's top is at negative y: the lifted car body spans
// y -14 to +5) and a rotation with x right and z forward has y down. The contract text says "up"; the camera port (S1) confirms or flips this one
// constant, which negates the projection's y.
constexpr bool kCameraRowOneIsDown = true;

// The aspect the game's picture has at its 640 columns across: the reference width over 448 lines (the oracle's frames are 597 x 448). A picture of another aspect is wider or narrower than the game's field of
// view (horizontal-plus), and the 640 columns span the reference width of it.
constexpr float kReferenceAspect = 597.0f / 448.0f;
// How many times as wide as the game's picture a picture of `aspect` shows (horizontal-plus, the rule `cameraMatrices` widens the horizontal field of view by), never under 1: the factor a car's `view::carDrawn`
// takes (a picture narrower than the game's crops it and draws the game's set of cars). `aspect` is the view's own (a split screen's half is a picture of that half).
constexpr float horizontalWidening(float aspect) { return aspect > kReferenceAspect ? aspect / kReferenceAspect : 1.0f; }

// The game's picture in the units its programs draw in: 640 columns and 448 frame lines (224 field lines).
constexpr float kReferenceColumns = 640.0f, kReferenceRows = 448.0f;

// The game's picture as its programs project it (the smoke's sprites and the lamps): the tangents of the half fields of view and the focal length in columns (320 over the horizontal tangent; the game's x scale is 1).
struct GamePicture {
  float tanAcross, tanDown, focal;
};
GamePicture gamePictureOf(const view::CameraFacts& camera);

// The first and second values of the halton sequence of `index` (bases 2 and 3), in [0, 1): the sub-pixel offset of a jittered frame.
struct Halton {
  float x = 0.0f, y = 0.0f;
};
Halton halton(std::uint32_t index);

struct CameraMatrices {
  core::Mat4 viewProjection;     // world to clip, the clip offset by `jitter` (in clip units, before the divide by w)
  core::Mat4 skyViewProjection;  // the sky's: the camera's rotation, the sky sunk by the eye's height, no eye translation
};

// `aspect` is width over height of the picture the facts are drawn into. Preconditions (checked by the caller, `validCamera`): 0 < near < far, a
// vertical and a horizontal field of view in (0, pi).
CameraMatrices cameraMatrices(const view::CameraFacts& camera, float aspect, float jitterX, float jitterY);

// The clip-space enlargement of a letterboxed picture (screen_fill.h), applied after the projection: x and y times the zoom about the clip's centre column and the fill's centre line (the game's line `g` is
// at y = 1 - 2 g / 448 of the clip, the top +1). The identity for no fill.
core::Mat4 fillMatrix(const ScreenFill& fill);

// Whether the camera's planes and field of view can make a projection.
bool validCamera(const view::CameraFacts& camera);

}  // namespace kamata::render
