// The wheel's torque sender without a device (src/host/wheel_ffb_sender.h; RRV-arcade/FFB-IMPLEMENTATION-PLAN.md
// Phase 2 and 5): a fake device and a deterministic wait, so the watchdog, the soft start, the clamps, the two
// periodic channels and the impact envelope are checked without hardware.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <thread>

#include "check.h"
#include "host/wheel_ffb_model.h"
#include "host/wheel_ffb_sender.h"

int g_failures = 0;

using namespace kamata;
using namespace std::chrono_literals;

namespace {

// The wait the sender uses instead of SDL's precise one: a millisecond of the standard clock, so the loop's timing
// is real enough for the watchdog and the soft start and its steps are bounded.
void waitOneMillisecond(std::uint32_t) { std::this_thread::sleep_for(1ms); }

class FakeDevice final : public host::FfbDevice {
 public:
  void apply(const host::FfbOutput& output) override {
    const std::lock_guard<std::mutex> lock(mutex_);
    last_ = output;
  }
  host::FfbOutput last() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    return last_;
  }

 private:
  mutable std::mutex mutex_;
  host::FfbOutput last_{};
};

host::FfbState rolling() {
  host::FfbState state;
  state.active = true;
  state.speed = 40.0f;
  state.lateral = 0.15f;   // a slip angle of about 9 degrees
  return state;
}

// Posts `state` for `ms` so that the soft start can finish, then settles once.
void hold(host::WheelFfbSender& sender, const host::FfbState& state, int ms) {
  for (int elapsed = 0; elapsed < ms; elapsed += 20) {
    sender.post(state);
    std::this_thread::sleep_for(20ms);
  }
  sender.settle();
}

void aStopAppliesZero() {
  FakeDevice device;
  host::FfbTuning tuning;
  host::WheelFfbSender sender(device, tuning, waitOneMillisecond);
  hold(sender, rolling(), 600);
  sender.stop();
  const host::FfbOutput out = device.last();
  CHECK(out.constant == 0.0f && out.texture == 0.0f && out.engine == 0.0f);
}

void theWatchdogZeroesWhenSnapshotsStop() {
  FakeDevice device;
  host::FfbTuning tuning;
  host::WheelFfbSender sender(device, tuning, waitOneMillisecond);
  hold(sender, rolling(), 600);
  CHECK(std::fabs(device.last().constant) > 0.01f);   // it was asking for torque
  std::this_thread::sleep_for(250ms);                 // longer than the 100 ms watchdog, with no post
  sender.settle();
  CHECK(std::fabs(device.last().constant) < 0.01f);
}

void theSoftStartRampsAFirstSnapshot() {
  FakeDevice device;
  host::FfbTuning tuning;
  host::WheelFfbSender sender(device, tuning, waitOneMillisecond);
  sender.post(rolling());
  sender.settle();
  const float atOnce = std::fabs(device.last().constant);
  hold(sender, rolling(), 600);
  CHECK(std::fabs(device.last().constant) > atOnce + 0.01f);
}

void theMasterClampAndThePeriodicChannelsStayBounded() {
  FakeDevice device;
  host::FfbTuning tuning;
  tuning.gain = 10.0f;
  tuning.maxTorqueNm = 0.25f;
  host::FfbState hard = rolling();
  hard.lateral = 0.6f;
  hard.steeringAngle = 1.5f;
  hard.slipRate = -8.0f;
  hard.travelRate = {4.0f, 4.0f, 4.0f, 4.0f};
  hard.edge = true;
  hard.revs = 8000.0f;
  hard.load = 1.0f;
  host::WheelFfbSender sender(device, tuning, waitOneMillisecond);
  hold(sender, hard, 600);
  const host::FfbOutput out = device.last();
  const float cap = tuning.maxTorqueNm / tuning.devicePeakTorqueNm;
  CHECK(std::fabs(out.constant) <= cap + 1.0e-4f);
  CHECK(out.texture >= 0.0f && out.texture <= cap + 1.0e-4f);
  CHECK(out.engine >= 0.0f && out.engine <= cap + 1.0e-4f);
  CHECK(std::fabs(out.constant) + out.texture + out.engine <= cap + 1.0e-4f);   // one budget
  CHECK(out.texture > 0.0f);                                                                 // a kerb is felt
}

void theTextureIsSilentOnSmoothRoadAndLowOnABump() {
  FakeDevice device;
  host::FfbTuning tuning;
  host::WheelFfbSender sender(device, tuning, waitOneMillisecond);

  host::FfbState smooth = rolling();
  smooth.lateral = 0.0f;   // a steady wheel on smooth tarmac: no constant, no jerk
  hold(sender, smooth, 700);
  CHECK(device.last().texture == 0.0f);   // the sine is silent

  host::FfbState bumpy = smooth;
  for (int tick = 0; tick < 60; ++tick) {   // a rough surface: the suspension's rate alternates each snapshot
    const float sign = tick % 2 == 0 ? 4.0f : -4.0f;
    bumpy.travelRate = {sign, sign, sign, sign};
    sender.post(bumpy);
    std::this_thread::sleep_for(20ms);
  }
  sender.settle();
  const host::FfbOutput out = device.last();
  CHECK(out.texture > 0.0f);
  CHECK(out.texture <= tuning.textureNm / tuning.devicePeakTorqueNm + 1.0e-4f);   // the road texture is a small share
}

void anImpactIsAShortShake() {
  FakeDevice device;
  host::FfbTuning tuning;
  host::WheelFfbSender sender(device, tuning, waitOneMillisecond);
  host::FfbState calm;
  calm.active = true;   // no speed, no lateral: the constant part is zero
  hold(sender, calm, 600);
  host::FfbState hit = calm;
  hit.impact = 1.0f;
  sender.post(hit);
  sender.settle();
  CHECK(std::fabs(device.last().constant) > 0.05f);   // the hit is felt
  hold(sender, calm, 800);                             // the envelope decays while the car stays calm
  CHECK(std::fabs(device.last().constant) < 0.02f);
}

host::FfbState landed(host::FfbState state) {
  state.wheelsDown = 4;
  return state;
}

// Posts an airborne snapshot with the given fall speed, then the touchdown snapshot: the gate sees a real airtime
// and the pre-integration fall speed the tick leaves in `verticalSpeed`.
void touchdown(host::WheelFfbSender& sender, float fallSpeed) {
  host::FfbState air;
  air.active = true;
  air.wheelsDown = 0;
  air.verticalSpeed = fallSpeed;
  sender.post(air);
  sender.settle();
  sender.post(landed(air));
  sender.settle();
}

void aHardLandingShakes() {
  FakeDevice device;
  host::FfbTuning tuning;
  host::WheelFfbSender sender(device, tuning, waitOneMillisecond);
  const host::FfbState calm = landed(host::FfbState{.active = true});
  hold(sender, calm, 600);
  touchdown(sender, -6.0f);
  CHECK(std::fabs(device.last().constant) > 0.05f);   // the fall is felt on touchdown
  hold(sender, calm, 800);                             // the heavier envelope decays on the ground
  CHECK(std::fabs(device.last().constant) < 0.02f);
}

void aSoftLandingAndANormalWheelDownStayQuiet() {
  FakeDevice device;
  host::FfbTuning tuning;
  host::WheelFfbSender sender(device, tuning, waitOneMillisecond);
  const host::FfbState calm = landed(host::FfbState{.active = true});
  hold(sender, calm, 600);

  host::FfbState air;
  air.active = true;
  air.wheelsDown = 0;
  air.verticalSpeed = -0.5f;   // a crest or a bump: under the threshold
  sender.post(air);
  sender.settle();
  sender.post(landed(air));
  sender.settle();
  CHECK(std::fabs(device.last().constant) < 0.01f);

  // A wheel down from a car that was never airborne is not a landing either.
  host::FfbState down;
  down.active = true;
  down.wheelsDown = 4;
  down.verticalSpeed = -20.0f;
  sender.post(down);
  sender.settle();
  CHECK(std::fabs(device.last().constant) < 0.01f);

  // The knob silences it even for the hardest fall.
  host::FfbTuning off = tuning;
  off.landingNm = 0.0f;
  sender.setTuning(off);
  touchdown(sender, -20.0f);
  CHECK(std::fabs(device.last().constant) < 0.01f);
}

// No belt: once the soft start is over, a change of the car's slip reaches the wheel within a few ticks, not over
// the tenth of a second a belt stage took.
void aChangeReachesTheWheelQuickly() {
  FakeDevice device;
  host::FfbTuning tuning;
  host::WheelFfbSender sender(device, tuning, waitOneMillisecond);
  host::FfbState straightOn = rolling();
  straightOn.lateral = 0.0f;
  hold(sender, straightOn, 700);
  CHECK(std::fabs(device.last().constant) < 0.01f);
  host::FfbState slide = rolling();
  slide.lateral = 0.4f;
  hold(sender, slide, 40);
  const float expected = host::wheelFfbTorque(slide, tuning, 0.0f).total / tuning.devicePeakTorqueNm;
  CHECK(std::fabs(device.last().constant - expected) < 0.15f * std::fabs(expected) + 0.01f);
}

}  // namespace

int main() {
  aStopAppliesZero();
  theWatchdogZeroesWhenSnapshotsStop();
  theSoftStartRampsAFirstSnapshot();
  theMasterClampAndThePeriodicChannelsStayBounded();
  theTextureIsSilentOnSmoothRoadAndLowOnABump();
  anImpactIsAShortShake();
  aHardLandingShakes();
  aSoftLandingAndANormalWheelDownStayQuiet();
  aChangeReachesTheWheelQuickly();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("wheel_ffb_sender_unit: all checks passed\n");
  return 0;
}
