#include "host/wheel_ffb_model.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace kamata::host {

namespace {

float clamp(float value, float low, float high) { return value < low ? low : value > high ? high : value; }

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

// A plain number (Nm, hertz, degrees, a speed), not a fraction: `KAMATA_FFB_PEAK_NM`, `_BELT_HZ`, `_ROTATION`.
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

FfbTorque wheelFfbTorque(const FfbState& state, const FfbTuning& tuning, float steeringRate) {
  FfbTorque out;
  if (!state.active || state.paused || tuning.gain <= 0.0f || tuning.maxTorqueNm <= 0.0f) return out;

  const float speed = std::fabs(state.speed);
  const float speedFactor = clamp(speed / 45.0f, 0.0f, 1.0f);

  // The self-aligning torque: the front wheels' lateral force when the simulation gives one, else the classic
  // sin(2 * slip angle), which peaks at about 45 degrees and falls away after it. The lateral value is the game's
  // velocity bearing; at a crawl it is divided by 1 so the sign stays finite.
  float sat = std::sin(2.0f * clamp(std::atan2(state.lateral, std::max(speed, 1.0f)), -0.6f, 0.6f));
  if (std::fabs(state.frontForce) > 1.0e-3f) sat = clamp(state.frontForce / 6000.0f, -1.0f, 1.0f);

  // Understeer: the wheel goes light when the front is saturated. `slipRate` is the model's main cue; the SAT is
  // reduced and the missing torque is left to the texture and the impact cues.
  const float under = clamp(std::fabs(state.slipRate) / 6.0f, 0.0f, 1.0f);
  out.understeer = tuning.understeer * under;
  sat *= 1.0f - 0.6f * out.understeer;
  out.sat = tuning.satNm * sat * speedFactor;

  // Damping opposes the rate of the steering angle; friction opposes any motion with a tanh so that it is smooth
  // at rest. Both are scaled with speed, so that a parked car does not fight the player. The rate is the game's
  // front-wheel rate; the hand wheel's own rate is the sender's belt term.
  out.damping = -tuning.dampingNm * clamp(steeringRate / 8.0f, -1.0f, 1.0f) * speedFactor;
  out.friction = -tuning.frictionNm * std::tanh(steeringRate / 3.0f);

  // The centring spring acts on the hand wheel's own angle (not the car's steering angle, which is the game's
  // rate-limited and saturated response and made the old spring nearly invisible). It is strongest at a crawl and
  // lighter at speed, and it yields to the SAT and disappears on understeer: when the front is loaded the
  // self-aligning torque owns the wheel, and a saturated front is not propped up by the spring.
  const float satAuthority = clamp(std::fabs(out.sat) / std::max(tuning.satNm, 1.0e-3f), 0.0f, 1.0f);
  const float understeerYield = 1.0f - clamp(out.understeer, 0.0f, 1.0f);
  out.spring = -tuning.springNm * state.wheelPosition * (1.0f - 0.5f * speedFactor) * (1.0f - 0.85f * satAuthority) * understeerYield;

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
  out.total = clamp(clamp(sum, -tuning.maxTorqueNm, tuning.maxTorqueNm) * tuning.gain, -tuning.maxTorqueNm, tuning.maxTorqueNm);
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

  tuning.belt = boolOf("KAMATA_FFB_BELT", tuning.belt);
  tuning.beltResonanceHz = numberOf("KAMATA_FFB_BELT_HZ", tuning.beltResonanceHz, 5.0, 100.0);
  tuning.beltDampingRatio = numberOf("KAMATA_FFB_BELT_DAMPING", tuning.beltDampingRatio, 0.1, 2.0);
  tuning.beltFrictionNm = numberOf("KAMATA_FFB_BELT_FRICTION", tuning.beltFrictionNm, 0.0, 3.0);
  tuning.beltViscousNmPerRadSec = numberOf("KAMATA_FFB_BELT_VISCOUS", tuning.beltViscousNmPerRadSec, 0.0, 2.0);
  tuning.beltSlewNmPerSec = numberOf("KAMATA_FFB_BELT_SLEW", tuning.beltSlewNmPerSec, 5.0, 500.0);
  tuning.wheelRotationDegrees = numberOf("KAMATA_FFB_ROTATION", tuning.wheelRotationDegrees, 90.0, 1080.0);

  tuning.textureThreshold = fractionOf("KAMATA_FFB_TEXTURE_THRESHOLD", tuning.textureThreshold, 0.0, 1.0);
  tuning.landingMin = numberOf("KAMATA_FFB_LANDING_MIN", tuning.landingMin, 0.0, 100.0);
  tuning.landingFull = numberOf("KAMATA_FFB_LANDING_FULL", tuning.landingFull, 0.0, 200.0);
  return tuning;
}

FfbTuning wheelFfbTuningFromEnvironment() { return wheelFfbTuningFromEnvironment(FfbTuning{}); }

}  // namespace kamata::host
