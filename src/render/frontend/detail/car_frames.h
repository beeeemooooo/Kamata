#pragma once
// Where a car's frames are in the world: the car's own, and each wheel's (internal to the frontend; a header so that the lockstep against the original's draw record can
// call the same function the frame does, docs/behaviour/view.md 1).
#include "core/rotation.h"
#include "render/frontend/detail/matrix.h"
#include "render/frontend/car_frame.h"
#include "view/view_facts.h"

namespace kamata::render::detail {

// A wheel's frame in the world, composed as the game's draw record does it (`0x201540`): a point of the wheel's part is spun about the axle (the car's x axis; by minus the
// angle), turned by the steering about the car's up axis, put at the wheel's anchor (the vector in the car's wheel record: the model's mount times the ride scale with
// the suspension's height; the car's mesh units) and carried by the car's pose, which is the draw record's matrix (the body's: it holds the shift of the car's centre
// offset). The fixed piece beside the wheel does not spin. A positive spin rolls the car forward: the wheel's top (negative y, the world has y down) moves to +z, which is
// the matrix of the negated angle (core::rotationX(a) takes the top to -z). Then the game's camber (a turn about the car's z axis) and the front pair's steering as the orientation
// step (`0x207570`) aims it, both in the facts (`WheelFacts::camber` and `yaw`, `sim::wheelAim`).
inline core::Mat4 wheelWorld(const view::CarFacts& car, unsigned wheel, bool spins) {
  const view::WheelFacts& w = car.wheels[wheel];
  const core::Mat4 aimed = concat(core::rotationZ(w.camber), core::rotationY(0.0f - w.yaw));
  core::Mat4 local = spins ? concat(core::rotationX(0.0f - w.spin), aimed) : aimed;
  local = concat(local, translation(w.anchor));
  return concat(local, car.pose);
}

// The frame of an extra piece (the car draw `0x227298`'s cases on the car's class, docs/behaviour/car-draw-passes.md 10): the identity turned as the hinge says (a lamp: about x by the car's lamp turn, `0x2CA680`,
// then about y by the fixed turn, `0x2CA720`; a steering piece: about y by minus the steering, then about x by the fixed turn), carried by the car's matrix, with the hinge's point through that matrix as its place.
inline core::Mat4 extraPieceWorld(const core::Mat4& carFrame, const SceneCarHinge& hinge, const view::ExtraPieceFacts& facts) {
  const bool lamp = hinge.turn == CarHingeTurn::Lamp;
  core::Mat4 local = lamp ? core::turnedAboutX(facts.lampTurn) : core::turnedAboutY(0.0f - facts.steering);   // (the game's negation: zero less the angle, so no steering is a turn by plus zero)
  if (hinge.hasFixedTurn) local = core::rotateRows(lamp ? core::rotationY(hinge.fixedTurn) : core::rotationX(hinge.fixedTurn), local);
  return concat(concat(local, translation(hinge.hinge[0], hinge.hinge[1], hinge.hinge[2])), carFrame);
}

// The world matrix of the car's own frame or of one of its wheels' (an extra piece's is `extraPieceWorld`, from the car's).
inline core::Mat4 frameWorld(const view::CarFacts& car, CarFrame frame, unsigned wheel) {
  if (car.rig.present) return car.rig.frames[frame == CarFrame::SpinningWheel ? 1u + wheel : frame == CarFrame::FixedWheel ? 5u + wheel : 0u];   // the frames the facts carry (the cinematic's rigs)
  switch (frame) {
    case CarFrame::SpinningWheel: return wheelWorld(car, wheel, true);
    case CarFrame::FixedWheel: return wheelWorld(car, wheel, false);
    case CarFrame::Car:
    case CarFrame::ExtraPiece: break;
  }
  return car.pose;
}

}  // namespace kamata::render::detail
