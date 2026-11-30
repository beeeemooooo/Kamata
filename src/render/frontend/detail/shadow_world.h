#pragma once
// Where a car's shadow volume is in the world (internal to the frontend; docs/behaviour/car-draw-passes.md 4.3 and 4.4). The volume's mesh is the footprint's prisms with the cap at y = 0 and the end
// `kShadowExtrusion` lower (scene_cars.cpp); this is the matrix the car draw puts it at, a header so that the lockstep against the original's draw record calls the same function the frame does.
#include "core/rotation.h"
#include "render/frontend/detail/matrix.h"
#include "view/view_facts.h"

namespace kamata::render::detail {

// How far above the wheels' bottom plane the shadow volume's cap lies for a car with no shadow frame (the menus', the tools'; the car's mesh units). The game's prisms reach well below the road and darken it
// where it is inside them (Z-pass, so the road must be below the cap and above the end). Tick 1921 (K3b, observed): with the cap at the plane (lift 0) rows 320 to 346 are 17.3 off the oracle; 0.4 leaves the rows
// behind the car at 3.9; the error is the same, 2.2 there and 2.9 of the rows below the car, for lifts 0.8 to 2.0; the capture's own caps fit 0.9 above to 1.3 below the plane (docs/status/k3b-cars.md). Ours.
inline constexpr float kShadowLift = 1.2f;

// How far the mesh's prisms reach below their cap, in the car's mesh units: the end a car with no shadow frame keeps (fitted from the capture's volumes, 20.8 to 21.1 for four cars of the aligned capture and
// 22.7 for the player's). A race's car moves the end to the game's depth (`view::ShadowFacts::endDrop`).
inline constexpr float kShadowExtrusion = 21.0f;

// Whether the car draw draws the car's shadow: the game's draw skips it when the draw record's depth is not above zero (`0x227298` before `0x223E98`); a car with no frame always has one.
inline bool castsShadow(const view::CarFacts& car) { return !car.shadow.present || car.shadow.endDrop > 0.0f; }

// The volume's world matrix. A race's car (`ShadowFacts::present`): the game's frame (the car pass's `+0x50` matrix: turned about z by the roll, about x by the pitch, moved `drop` along y, then the car's
// pose), with the mesh's y axis replaced by straight down in the world, scaled so the end (y = `kShadowExtrusion`) lands `endDrop` below the cap: `0x223E98` makes the end from the same matrix with its
// translation moved down by that much, and the cap (y = 0) does not see the axis. A car with no frame: the plane y = 0 of the car's frame is at the wheels' centres' height on average, so the cap is moved down
// (the game's y runs down) by the wheels' radius less `kShadowLift`, in the car's own frame.
inline core::Mat4 shadowWorld(const view::CarFacts& car, float wheelRadius) {
  if (car.shadow.present) {
    core::Mat4 world = concat(concat(concat(core::rotationZ(car.shadow.roll), core::rotationX(car.shadow.pitch)), translation(0.0f, car.shadow.drop, 0.0f)), car.pose);
    world.row[1] = {0.0f, car.shadow.endDrop / kShadowExtrusion, 0.0f, 0.0f};
    return world;
  }
  float wheelHeight = 0.0f;
  for (const view::WheelFacts& wheel : car.wheels) wheelHeight += wheel.anchor.y;
  return concat(translation(0.0f, wheelHeight / static_cast<float>(car.wheels.size()) + wheelRadius - kShadowLift, 0.0f), car.pose);
}

}  // namespace kamata::render::detail
