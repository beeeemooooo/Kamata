#pragma once
// 0x2084D0: one wheel's suspension travel for one tick, and the two points it publishes (docs/behaviour/fields-wheel.md; the
// role is assumed from the arithmetic). A pure function of values; the guest offsets are in tests/v1/thunks/wheel_fields.h.
//
// The travel is driven by the force -(springForce * leverRatio): velocity += force * dt, travel += velocity * dt. It is
// clamped to [0, travelMax], and a travel above `travelLimit` is held at the limit (velocity cleared) and flagged. `lag` is
// travelLimit + (previous - travel), `rate` the travel speed from the (possibly raised) previous travel, `rateChange` its
// change. The anchor (the wheel's mount with the travel added to its y) and the mount are carried to world space by the car's
// matrix.
#include "core/vec4.h"

namespace kamata::sim {

struct WheelTravelState {
  float travel;
  float velocity;
  float rate;
};

struct WheelTravelInputs {
  float springForce;  // the spring force of the spring and damper step (spring_damper.h)
  float leverRatio;
  float travelMax;
  float travelLimit;
  float raiseValue;   // the previous travel follows an increase only when this is not negative
  float dt;
  core::Vec4 mount;   // the mount point; its w lane is read by the second transform only
  core::Mat4 carMatrix;
};

struct WheelTravelResult {
  WheelTravelState state;
  float previousTravel;  // the travel at the start of the tick, raised to the new one when it rose
  float force;
  float lag;
  float rateChange;
  bool atLimit;          // the original stores 1 or 0 in the wheel record, and counts the car's limit hits
  bool floorHitAtLimit;  // the car's counter of floor hits goes up by one
  core::Vec4 anchor;
  core::Vec4 anchorWorld;
  core::Vec4 mountWorld;
};

inline WheelTravelResult updateWheelTravel(WheelTravelState state, const WheelTravelInputs& in) {
  WheelTravelResult r{};
  const float previous = state.travel;
  r.force = -(in.springForce * in.leverRatio);
  state.velocity = state.velocity + r.force * in.dt;
  float travel = previous + state.velocity * in.dt;
  if (in.travelMax < travel)
    travel = in.travelMax;
  else if (travel < 0.0f)
    travel = 0.0f;
  r.atLimit = in.travelLimit < travel;
  if (r.atLimit) {
    travel = in.travelLimit;
    state.velocity = 0.0f;
  }
  if (in.travelMax < travel) {
    travel = in.travelMax;
    state.velocity = 0.0f;
  } else if (travel < 0.0f) {
    travel = 0.0f;
    state.velocity = 0.0f;
    r.floorHitAtLimit = r.atLimit;
  }
  r.lag = in.travelLimit + (previous - travel);
  r.previousTravel = previous < travel && 0.0f <= in.raiseValue ? travel : previous;
  const float rate = (travel - r.previousTravel) / in.dt;
  r.rateChange = rate - state.rate;
  state.rate = rate;
  state.travel = travel;
  r.state = state;
  r.anchor = {in.mount.x, in.mount.y + travel, in.mount.z, 1.0f};
  r.anchorWorld = core::transform(in.carMatrix, r.anchor);
  r.mountWorld = core::transform(in.carMatrix, in.mount);
  return r;
}

}  // namespace kamata::sim
