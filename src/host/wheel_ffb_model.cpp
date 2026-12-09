#include "host/wheel_ffb_model.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

namespace kamata::host {

namespace {

float clamp(float value, float low, float high) { return value < low ? low : value > high ? high : value; }

// A component from the environment as a percentage (0..200, 100 is the default): `KAMATA_FFB_SAT=80` is four
// fifths. A missing or unreadable value keeps `fallback`.
float tuningOf(const char* name, float fallback) {
  const char* value = std::getenv(name);
  if (value == nullptr || *value == '\0') return fallback;
  char* end = nullptr;
  const double percent = std::strtod(value, &end);
  if (end == value || *end != '\0') return fallback;
  return static_cast<float>(std::clamp(percent, 0.0, 200.0) / 100.0);
}

float gainOf(const char* name, float fallback) {
  const char* value = std::getenv(name);
  if (value == nullptr || *value == '\0') return fallback;
  char* end = nullptr;
  const double number = std::strtod(value, &end);
  if (end == value || *end != '\0') return fallback;
  return static_cast<float>(std::clamp(number, 0.0, 1.0));
}

// A plain number from the environment (a speed, not a fraction): `KAMATA_FFB_LANDING_MIN`/`_FULL`.
float numberOf(const char* name, float fallback, double low, double high) {
  const char* value = std::getenv(name);
  if (value == nullptr || *value == '\0') return fallback;
  char* end = nullptr;
  const double number = std::strtod(value, &end);
  if (end == value || *end != '\0') return fallback;
  return static_cast<float>(std::clamp(number, low, high));
}

}  // namespace

FfbTorque wheelFfbTorque(const FfbState& state, const FfbTuning& tuning, float steeringRate) {
  FfbTorque out;
  if (!state.active || state.paused || tuning.gain <= 0.0f || tuning.maxTorque <= 0.0f) return out;

  const float speed = std::fabs(state.speed);
  const float speedFactor = clamp(speed / 45.0f, 0.0f, 1.0f);

  // The self-aligning torque: the front wheels' lateral force when the simulation gives one, else the classic
  // sin(2 * slip angle), which peaks at about 45 degrees and falls away after it. The lateral value is the game's
  // velocity bearing; at a crawl it is divided by 1 so the sign stays finite.
  float sat = std::sin(2.0f * clamp(std::atan2(state.lateral, std::max(speed, 1.0f)), -0.6f, 0.6f));
  if (std::fabs(state.frontForce) > 1.0e-3f) sat = clamp(state.frontForce / 6000.0f, -1.0f, 1.0f);

  // Understeer: the wheel goes light when the front is saturated. `slipRate` is the model's main cue; the SAT is
  // reduced and the missing torque is left to the texture and the impact cues (Phase 3).
  const float under = clamp(std::fabs(state.slipRate) / 6.0f, 0.0f, 1.0f);
  out.understeer = tuning.understeer * under;
  sat *= 1.0f - 0.6f * out.understeer;
  out.sat = tuning.sat * sat * speedFactor;

  // Damping opposes the rate of the steering angle; friction opposes any motion with a tanh so that it is smooth
  // at rest. Both are scaled with speed, so that a parked car does not fight the player.
  out.damping = -tuning.damping * clamp(steeringRate / 8.0f, -1.0f, 1.0f) * speedFactor;
  out.friction = -tuning.friction * std::tanh(steeringRate / 3.0f);

  // A low-speed centring spring: full below walking pace, gone at speed, where the SAT does the centring.
  out.spring = -tuning.spring * (state.steeringAngle / 1.5f) * (1.0f - 0.6f * speedFactor);

  // The understeer scrub: a vibration trigger, not a magnitude. The road's own roughness is the sender's (it needs
  // the suspension's change from one tick to the next); the model only supplies this persistent cue. It obeys both
  // knobs, so `texture = 0` or `understeer = 0` leaves the texture channel silent.
  out.scrub = clamp(tuning.understeer * tuning.texture * under, 0.0f, 1.0f);

  // A hit's level, not a bias: the sender latches a rising edge into a short decaying shake, alternating its first
  // direction so a wall or a car does not always kick the wheel the same way. Contact alone still gives a bump.
  const float hit = state.impact > 0.0f ? clamp(state.impact, 0.0f, 1.0f) : (state.contact ? 0.35f : 0.0f);
  out.impact = clamp(tuning.impactStrength * hit * tuning.gain, 0.0f, tuning.maxTorque);

  // The engine's firing sine: four cylinders' firing rate from the revs, capped to a frequency a wheel can render
  // (a direct-drive base is not a speaker), and quiet until the throttle loads it. Raw 0..1; the sender scales it.
  out.engine = clamp(tuning.engine * clamp(std::fabs(state.revs) / 9000.0f, 0.0f, 1.0f) * clamp(state.load, 0.0f, 1.0f), 0.0f, 1.0f);
  out.engineHz = clamp(std::fabs(state.revs) * 2.0f / 60.0f, 20.0f, 110.0f);

  const float sum = out.sat + out.damping + out.friction + out.spring;
  out.total = clamp(clamp(sum, -1.0f, 1.0f) * tuning.gain, -tuning.maxTorque, tuning.maxTorque);
  return out;
}

FfbTuning wheelFfbTuningFromEnvironment(const FfbTuning& base) {
  FfbTuning tuning = base;
  tuning.gain = gainOf("KAMATA_FFB_GAIN", tuning.gain);
  tuning.maxTorque = gainOf("KAMATA_FFB_MAX", tuning.maxTorque);
  tuning.sat = tuningOf("KAMATA_FFB_SAT", tuning.sat);
  tuning.damping = tuningOf("KAMATA_FFB_DAMPING", tuning.damping);
  tuning.friction = tuningOf("KAMATA_FFB_FRICTION", tuning.friction);
  tuning.spring = tuningOf("KAMATA_FFB_SPRING", tuning.spring);
  tuning.texture = tuningOf("KAMATA_FFB_TEXTURE", tuning.texture);
  tuning.impactStrength = tuningOf("KAMATA_FFB_IMPACT", tuning.impactStrength);
  tuning.landingStrength = tuningOf("KAMATA_FFB_LANDING", tuning.landingStrength);
  tuning.engine = tuningOf("KAMATA_FFB_ENGINE", tuning.engine);
  tuning.understeer = tuningOf("KAMATA_FFB_UNDERSTEER", tuning.understeer);
  tuning.textureThreshold = gainOf("KAMATA_FFB_TEXTURE_THRESHOLD", tuning.textureThreshold);
  tuning.landingMin = numberOf("KAMATA_FFB_LANDING_MIN", tuning.landingMin, 0.0, 100.0);
  tuning.landingFull = numberOf("KAMATA_FFB_LANDING_FULL", tuning.landingFull, 0.0, 200.0);
  return tuning;
}

FfbTuning wheelFfbTuningFromEnvironment() { return wheelFfbTuningFromEnvironment(FfbTuning{}); }

}  // namespace kamata::host
