// The wheel's torque model without a device (src/host/wheel_ffb_model.h; RRV-arcade/FFB-IMPLEMENTATION-PLAN.md
// Phase 2 and 3): the signs of the self-aligning torque and the centring spring, damping against the rate, the
// understeer's reduction, the master clamp, and the inactive/paused zero.
#include <cmath>
#include <cstdio>

#include "check.h"
#include "host/wheel_ffb_model.h"

int g_failures = 0;

using namespace kamata;

namespace {

host::FfbState straight() {
  host::FfbState state;
  state.active = true;
  state.speed = 40.0f;   // nearly the model's full speed factor
  return state;
}

void anInactiveOrPausedStateIsZero() {
  host::FfbTuning tuning;
  CHECK(host::wheelFfbTorque(host::FfbState{}, tuning, 0.0f).total == 0.0f);
  host::FfbState paused = straight();
  paused.paused = true;
  CHECK(host::wheelFfbTorque(paused, tuning, 0.0f).total == 0.0f);
}

void theSpringCentresAtLowSpeed() {
  host::FfbState parked;
  parked.active = true;
  parked.steeringAngle = 1.0f;
  const host::FfbTorque torque = host::wheelFfbTorque(parked, host::FfbTuning{}, 0.0f);
  CHECK(torque.spring < 0.0f && torque.total < 0.0f);   // a right angle is pushed left
}

void theSelfAligningTorqueFollowsTheLateralValue() {
  host::FfbState left = straight();
  left.lateral = 10.0f;
  const host::FfbTorque out = host::wheelFfbTorque(left, host::FfbTuning{}, 0.0f);
  CHECK(out.sat > 0.0f && out.total > 0.0f);
  left.lateral = -10.0f;
  CHECK(host::wheelFfbTorque(left, host::FfbTuning{}, 0.0f).sat < 0.0f);
}

void dampingAndFrictionOpposeTheRate() {
  host::FfbState turning = straight();
  const host::FfbTorque out = host::wheelFfbTorque(turning, host::FfbTuning{}, 8.0f);
  CHECK(out.damping < 0.0f && out.friction < 0.0f);
  CHECK(host::wheelFfbTorque(turning, host::FfbTuning{}, -8.0f).total > 0.0f);
}

void understeerMakesTheWheelLighter() {
  host::FfbState grip = straight();
  grip.lateral = 10.0f;
  host::FfbState slip = grip;
  slip.slipRate = 6.0f;
  CHECK(std::fabs(host::wheelFfbTorque(slip, host::FfbTuning{}, 0.0f).total) < std::fabs(host::wheelFfbTorque(grip, host::FfbTuning{}, 0.0f).total));
  CHECK(host::wheelFfbTorque(slip, host::FfbTuning{}, 0.0f).scrub > host::wheelFfbTorque(grip, host::FfbTuning{}, 0.0f).scrub);   // the scrub is felt
}

void theScrubAndTheEngineAreTriggers() {
  host::FfbState sliding = straight();
  sliding.lateral = 10.0f;
  sliding.slipRate = 6.0f;
  const host::FfbTorque scrub = host::wheelFfbTorque(sliding, host::FfbTuning{}, 0.0f);
  CHECK(scrub.scrub > 0.0f && scrub.scrub <= 1.0f);   // the sender turns this into a texture burst

  host::FfbTuning noTexture;
  noTexture.texture = 0.0f;
  CHECK(host::wheelFfbTorque(sliding, noTexture, 0.0f).scrub == 0.0f);   // the texture knob silences it
  host::FfbTuning noUndersteer;
  noUndersteer.understeer = 0.0f;
  CHECK(host::wheelFfbTorque(sliding, noUndersteer, 0.0f).scrub == 0.0f); // so does the understeer knob

  host::FfbState revving = straight();
  revving.revs = 6000.0f;
  revving.load = 1.0f;
  const host::FfbTorque engine = host::wheelFfbTorque(revving, host::FfbTuning{}, 0.0f);
  CHECK(engine.engine > 0.0f && engine.engine <= 1.0f && engine.engineHz >= 20.0f && engine.engineHz <= 110.0f);
}

void anImpactIsALevelForTheSenderNotAConstantBias() {
  host::FfbTuning tuning;
  host::FfbState still = straight();
  host::FfbState hit = still;
  hit.impact = 1.0f;
  const host::FfbTorque noHit = host::wheelFfbTorque(still, tuning, 0.0f);
  const host::FfbTorque withHit = host::wheelFfbTorque(hit, tuning, 0.0f);
  CHECK(withHit.impact > 0.0f && withHit.impact <= tuning.maxTorque);
  CHECK(withHit.total == noHit.total);   // the shake is the sender's, so the constant force does not leak
}

void theMasterClampAndTheGainAreTheLastWord() {
  host::FfbTuning tuning;
  tuning.gain = 10.0f;
  tuning.maxTorque = 0.2f;
  host::FfbState hard = straight();
  hard.steeringAngle = 1.5f;
  hard.lateral = 30.0f;
  hard.slipRate = -8.0f;
  const float total = host::wheelFfbTorque(hard, tuning, 8.0f).total;
  CHECK(total <= tuning.maxTorque && total >= -tuning.maxTorque);
  tuning.gain = 0.0f;
  CHECK(host::wheelFfbTorque(hard, tuning, 8.0f).total == 0.0f);
}

}  // namespace

int main() {
  anInactiveOrPausedStateIsZero();
  theSpringCentresAtLowSpeed();
  theSelfAligningTorqueFollowsTheLateralValue();
  dampingAndFrictionOpposeTheRate();
  understeerMakesTheWheelLighter();
  theScrubAndTheEngineAreTriggers();
  anImpactIsALevelForTheSenderNotAConstantBias();
  theMasterClampAndTheGainAreTheLastWord();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("wheel_ffb_model_unit: all checks passed\n");
  return 0;
}
