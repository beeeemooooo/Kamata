#include "host/wheel_ffb_model.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace kamata::host {

namespace {

float clamp(float value, float low, float high) { return value < low ? low : value > high ? high : value; }

// The SAT's shape over the slip angle (radians): the tanh's scale, and where and over what span it eases off.
constexpr float kSatSlipScale = 0.12f;
constexpr float kSatFalloffStart = 0.7f;
constexpr float kSatFalloffSpan = 0.6f;
constexpr float kSatFullSpeed = 12.0f;   // the speed at which the slip angle is trusted fully
// The hand wheel's rates (rad/s at the rim) at which the damper is full and the friction has broken away.
constexpr float kDampingRate = 6.0f;
constexpr float kFrictionRate = 0.4f;

// A component from the environment as a percentage (0..200, 100 is the model's own): `KAMATA_FFB_SAT=80` is four
// fifths. A missing or unreadable value keeps 1.0.
float multiplierOf(const char* name) {
  const char* value = std::getenv(name);
  if (value == nullptr || *value == '\0') return 1.0f;
  char* end = nullptr;
  const double percent = std::strtod(value, &end);
  if (end == value || *end != '\0') return 1.0f;
  return static_cast<float>(std::clamp(percent, 0.0, 200.0) / 100.0);
}

// A fraction in [low, high] (`KAMATA_FFB_GAIN`, `KAMATA_FFB_MAX`).
float fractionOf(const char* name, float fallback, double low, double high) {
  const char* value = std::getenv(name);
  if (value == nullptr || *value == '\0') return fallback;
  char* end = nullptr;
  const double number = std::strtod(value, &end);
  if (end == value || *end != '\0') return fallback;
  return static_cast<float>(std::clamp(number, low, high));
}

// A plain number (Nm, hertz, degrees, a speed), not a fraction: `KAMATA_FFB_PEAK_NM`, `_SMOOTHING_HZ`, `_ROTATION`.
float numberOf(const char* name, float fallback, double low, double high) {
  return fractionOf(name, fallback, low, high);
}

// true/false, on/off, 1/0. An unreadable or missing value keeps `fallback`.
bool boolOf(const char* name, bool fallback) {
  const char* value = std::getenv(name);
  if (value == nullptr || *value == '\0') return fallback;
  const std::string text(value);
  if (text == "1" || text == "true" || text == "on" || text == "yes") return true;
  if (text == "0" || text == "false" || text == "off" || text == "no") return false;
  return fallback;
}

}  // namespace

FfbTorque wheelFfbTorque(const FfbState& state, const FfbTuning& tuning, float handRate) {
  FfbTorque out;
  if (!state.active || state.paused || tuning.gain <= 0.0f || tuning.maxTorqueNm <= 0.0f) return out;

  const float speed = std::fabs(state.speed);
  const float speedFactor = clamp(speed / 45.0f, 0.0f, 1.0f);

  // The self-aligning torque from the body's slip angle (`lateral` is minus it, in radians). A tanh rises quickly so
  // that an ordinary grip corner already loads the wheel (a 6 degree slip is about 70%), stays near full through a
  // drift so the countersteer is felt, and eases off past ~40 degrees as the tyres' pneumatic trail collapses. It
  // fades in over the first few units of speed: a parked car's slip angle is noise.
  const float slipAngle = clamp(state.lateral, -1.5f, 1.5f);
  const float pastPeak = clamp((std::fabs(slipAngle) - kSatFalloffStart) / kSatFalloffSpan, 0.0f, 1.0f);
  float sat = std::tanh(slipAngle / kSatSlipScale) * (1.0f - 0.35f * pastPeak);
  if (tuning.satInvert) sat = -sat;
  const float satSpeed = clamp(speed / kSatFullSpeed, 0.0f, 1.0f);

  // Understeer: the wheel goes light when the front is saturated. `slipRate` is the model's main cue; the SAT is
  // reduced and the missing torque is left to the texture's scrub.
  const float under = clamp(std::fabs(state.slipRate) / 6.0f, 0.0f, 1.0f);
  out.understeer = tuning.understeer * under;
  sat *= 1.0f - 0.6f * clamp(out.understeer, 0.0f, 1.0f);
  out.sat = tuning.satNm * sat * satSpeed;

  // Damping and friction act on the hand wheel's own rate (radians a second at the rim), not the game's rate-limited
  // front-wheel angle: on a direct-drive base a lagging damper feels like stickiness. The damper is light at a crawl
  // and full at speed; the friction is a small tanh so that it is smooth at rest.
  out.damping = -tuning.dampingNm * clamp(handRate / kDampingRate, -1.0f, 1.0f) * (0.3f + 0.7f * speedFactor);
  out.friction = -tuning.frictionNm * std::tanh(handRate / kFrictionRate);

  // The centring spring acts on the hand wheel's own angle. It is strongest at a crawl and fades to a quarter at
  // speed, where the SAT takes over, and it goes with the front on understeer. It does not yield to the SAT any
  // more: the two simply add, so the SAT's changes are felt on top of a steady centre instead of being cancelled.
  const float understeerYield = 1.0f - clamp(out.understeer, 0.0f, 1.0f);
  out.spring = -tuning.springNm * state.wheelPosition * (1.0f - 0.75f * speedFactor) * understeerYield;

  // The understeer scrub: a vibration trigger, not a magnitude. The road's own roughness is the sender's (it needs
  // the suspension's change from one tick to the next); the model only supplies this persistent cue. It obeys both
  // knobs, so `texture = 0` or `understeer = 0` leaves the texture channel silent.
  out.scrub = clamp(tuning.understeer * clamp(tuning.texture, 0.0f, 2.0f) * under, 0.0f, 1.0f);

  // A hit's level, not a bias: the sender latches a rising edge into a short decaying shake, alternating its first
  // direction so a wall or a car does not always kick the wheel the same way. Contact alone still gives a bump.
  const float hit = state.impact > 0.0f ? clamp(state.impact, 0.0f, 1.0f) : (state.contact ? 0.35f : 0.0f);
  out.impact = clamp(tuning.impactNm * hit, 0.0f, tuning.maxTorqueNm);

  // The engine's firing sine: four cylinders' firing rate from the revs, capped to a frequency a wheel can render
  // (a direct-drive base is not a speaker), and quiet until the throttle loads it. In Nm; the sender scales it.
  out.engine = clamp(tuning.engineNm * clamp(std::fabs(state.revs) / 9000.0f, 0.0f, 1.0f) * clamp(state.load, 0.0f, 1.0f), 0.0f, tuning.engineNm);
  out.engineHz = clamp(std::fabs(state.revs) * 2.0f / 60.0f, 20.0f, 110.0f);

  const float sum = out.sat + out.damping + out.friction + out.spring;
  out.total = clamp(sum * tuning.gain, -tuning.maxTorqueNm, tuning.maxTorqueNm);
  return out;
}

FfbTuning wheelFfbTuningFromEnvironment(const FfbTuning& base) {
  FfbTuning tuning = base;
  tuning.devicePeakTorqueNm = numberOf("KAMATA_FFB_PEAK_NM", tuning.devicePeakTorqueNm, 1.0, 20.0);
  // The old `KAMATA_FFB_MAX` was a fraction of the wheel's authority; it stays one, now over the Nm peak. The
  // direct `KAMATA_FFB_MAX_NM` wins when both are set.
  tuning.maxTorqueNm = fractionOf("KAMATA_FFB_MAX", tuning.maxTorqueNm / std::max(tuning.devicePeakTorqueNm, 1.0e-3f), 0.0, 1.0) * tuning.devicePeakTorqueNm;
  tuning.maxTorqueNm = numberOf("KAMATA_FFB_MAX_NM", tuning.maxTorqueNm, 0.0, 20.0);
  tuning.gain = fractionOf("KAMATA_FFB_GAIN", tuning.gain, 0.0, 1.0);

  tuning.satNm *= multiplierOf("KAMATA_FFB_SAT");
  tuning.dampingNm *= multiplierOf("KAMATA_FFB_DAMPING");
  tuning.frictionNm *= multiplierOf("KAMATA_FFB_FRICTION");
  tuning.springNm *= multiplierOf("KAMATA_FFB_SPRING");
  tuning.texture *= multiplierOf("KAMATA_FFB_TEXTURE");
  tuning.impactNm *= multiplierOf("KAMATA_FFB_IMPACT");
  tuning.landingNm *= multiplierOf("KAMATA_FFB_LANDING");
  tuning.engineNm *= multiplierOf("KAMATA_FFB_ENGINE");
  tuning.understeer *= multiplierOf("KAMATA_FFB_UNDERSTEER");

  tuning.satInvert = boolOf("KAMATA_FFB_SAT_INVERT", tuning.satInvert);
  tuning.smoothingHz = numberOf("KAMATA_FFB_SMOOTHING_HZ", tuning.smoothingHz, 5.0, 200.0);
  tuning.slewNmPerSec = numberOf("KAMATA_FFB_SLEW", tuning.slewNmPerSec, 5.0, 2000.0);
  tuning.wheelRotationDegrees = numberOf("KAMATA_FFB_ROTATION", tuning.wheelRotationDegrees, 90.0, 1080.0);

  tuning.textureThreshold = fractionOf("KAMATA_FFB_TEXTURE_THRESHOLD", tuning.textureThreshold, 0.0, 1.0);
  tuning.landingMin = numberOf("KAMATA_FFB_LANDING_MIN", tuning.landingMin, 0.0, 100.0);
  tuning.landingFull = numberOf("KAMATA_FFB_LANDING_FULL", tuning.landingFull, 0.0, 200.0);
  return tuning;
}

FfbTuning wheelFfbTuningFromEnvironment() { return wheelFfbTuningFromEnvironment(FfbTuning{}); }

}  // namespace kamata::host
