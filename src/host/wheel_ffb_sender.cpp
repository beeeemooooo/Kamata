#include "host/wheel_ffb_sender.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

#include "host/wheel_ffb_belt.h"
#include "host/wheel_ffb_model.h"

namespace kamata::host {

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kPeriod = std::chrono::milliseconds(1);
constexpr double kWatchdogSeconds = 0.10;
constexpr double kSoftStartSeconds = 0.5;
constexpr float kLowPassHertz = 20.0f;   // belt off: the old safety filter, in the direct-drive preset
constexpr float kPi = 3.14159265358979f;

// The constant force's cap leaves headroom for the cues, and the cues themselves share the same Nm budget so that
// a vibration can never clip the self-aligning torque.
constexpr float kConstantShare = 0.88f;

// The texture burst's envelope: the arcade's channel peak fell eight a tick on a 0..255 scale, which is this a
// second, so a single bump fades in about half a second. `kTextureSpan` is the jerk above the threshold that reaches
// full strength. The whole sine is silent below the threshold, so smooth tarmac gives no texture at all.
constexpr float kTextureFallPerSecond = 1.9f;
constexpr float kTextureSpan = 0.75f;

// The Coulomb term's rate scale (radians a second at the hand wheel): below it the belt grips, above it slides.
constexpr float kBeltFrictionRate = 0.35f;

float clamp(float value, float low, float high) { return value < low ? low : value > high ? high : value; }

double secondsSince(Clock::time_point then, Clock::time_point now) { return std::chrono::duration<double>(now - then).count(); }

// The two rates the model needs, from two consecutive snapshots: the front wheel's (for damping and friction) and
// the hand wheel's (for the belt's friction). They are held between snapshots, so the 1 kHz loop does not divide by
// its own millisecond.
struct SnapshotRates {
  float previousAngle = 0.0f, previousPosition = 0.0f;
  float front = 0.0f, wheel = 0.0f;
  Clock::time_point time{};
  bool have = false;

  void update(const FfbState& state, Clock::time_point now) {
    const float seconds = static_cast<float>(secondsSince(time, now));
    front = have && seconds > 0.0f ? (state.steeringAngle - previousAngle) / seconds : 0.0f;
    wheel = have && seconds > 0.0f ? (state.wheelPosition - previousPosition) / seconds : 0.0f;
    previousAngle = state.steeringAngle;
    previousPosition = state.wheelPosition;
    time = now;
    have = true;
  }
};

// A hit's short decaying shake: the sender latches a rising edge into it, it alternates its first direction, and it
// is felt for a while. It is added after the filters so that it is not smoothed into a push. The impact and the
// landing give it their own decay and frequency: a landing is heavier and slower than a wall.
struct DecayShake {
  explicit DecayShake(float seconds = 0.12f, float frequency = 12.0f) : decaySeconds(seconds), hertz(frequency) {}
  float level = 0.0f, phase = 0.0f, sign = 1.0f;
  float decaySeconds, hertz;
  void trigger(float amount) {
    level = std::max(level, amount);
    phase = 0.0f;
    sign = -sign;
  }
  void decay(float dt) {
    level *= std::exp(-dt / decaySeconds);
    phase += dt * 2.0f * 3.14159265358979f * hertz;
    if (level < 0.001f) level = 0.0f;
  }
  float value() const { return level <= 0.0f ? 0.0f : sign * level * std::cos(phase); }
  void reset() { level = 0.0f; }
};

// The touchdown gate: while the car is airborne (`wheelsDown` zero) it remembers the hardest fall, and the first
// snapshot with a wheel down asks for a landing shake scaled by it. The threshold keeps a crest, a kerb and a bump
// quiet, and only a real airtime counts: `wheelsDown` must have been zero on the previous snapshot. `verticalSpeed`
// is the tick's pre-integration velocity, so it is the fall speed on the landing tick.
struct LandingGate {
  std::uint32_t previousWheelsDown = 0;
  bool haveAirborne = false;
  float fallSpeed = 0.0f;
  float lastFall = 0.0f;

  float step(const FfbState& state, const FfbTuning& tuning, bool fresh) {
    if (!fresh) return 0.0f;
    if (!state.active) {   // a pause or a menu: a fall from before it is not a landing after it
      fallSpeed = 0.0f;
      lastFall = 0.0f;
      previousWheelsDown = 0;
      haveAirborne = false;
      return 0.0f;
    }
    const float falling = std::fabs(state.verticalSpeed);
    if (state.wheelsDown == 0) {
      fallSpeed = std::max(fallSpeed, falling);
      lastFall = fallSpeed;
      previousWheelsDown = 0;
      haveAirborne = true;
      return 0.0f;
    }
    const float fall = std::max(fallSpeed, falling);
    const bool touched = previousWheelsDown == 0 && haveAirborne;
    previousWheelsDown = state.wheelsDown;
    haveAirborne = false;
    fallSpeed = 0.0f;
    if (!touched || fall <= tuning.landingMin) return 0.0f;
    lastFall = fall;
    const float span = std::max(tuning.landingFull - tuning.landingMin, 1.0e-3f);
    return clamp((fall - tuning.landingMin) / span, 0.0f, 1.0f);
  }
};

// The belt, the constant force's low-pass and rate clamp, the texture burst's envelope, and the shared Nm budget.
// One call a loop: its output is what the device is asked for. The road texture is derived here, not in the model,
// because it needs the suspension's change from the previous snapshot: a steady wheel on smooth tarmac has no jerk
// and so no texture. A kerb is always full strength, and the understeer scrub arrives from the model as a trigger.
struct FfbFilters {
  float constant = 0.0f;   // belt off: the low-passed constant, Nm
  float engine = 0.0f;     // the smoothed engine level, Nm
  float lastOutput = 0.0f;
  BeltFilter beltFilter;
  std::array<float, 4> previousTravel{};
  bool haveTravel = false;
  float textureLevel = 0.0f;   // the burst's envelope, 0..1

  // The strongest texture trigger of this snapshot. Road roughness is the mean change of the four wheels' travel
  // rate; smooth tarmac is near zero, a bump is a spike, and a rough surface keeps it high. The speed gate keeps a
  // crawling car quiet, the kerb is always on, and the scrub is the model's understeer cue.
  float textureTrigger(const FfbTorque& torque, const FfbTuning& tuning, const FfbState& state) {
    float jerk = 0.0f;
    if (haveTravel) {
      for (std::size_t wheel = 0; wheel < previousTravel.size(); ++wheel) jerk += std::fabs(state.travelRate[wheel] - previousTravel[wheel]);
      jerk /= static_cast<float>(previousTravel.size());
    }
    previousTravel = state.travelRate;
    haveTravel = true;
    const float speedGate = clamp(std::fabs(state.speed) / 8.0f, 0.0f, 1.0f);
    const float road = clamp((jerk - tuning.textureThreshold) / kTextureSpan, 0.0f, 1.0f) * speedGate;
    const float kerb = state.edge ? 1.0f : 0.0f;
    return clamp(road > kerb ? road : kerb, torque.scrub, 1.0f);
  }

  // `handRate` is the hand wheel's angular rate in radians a second; the belt's friction uses it.
  FfbOutput step(const FfbTorque& torque, const FfbTuning& tuning, const FfbState& state, float dt, float softStart, float shakeNm, bool fresh, float handRate) {
    const float total = std::max(tuning.maxTorqueNm, 0.0f);
    const float target = clamp(torque.total * softStart, -total, total);
    float filtered = 0.0f;
    if (!state.active) {
      beltFilter.reset();
      constant = 0.0f;
      filtered = 0.0f;
    } else if (tuning.belt) {
      filtered = beltFilter.step(target, dt, tuning);
      // The belt's bearings and tension: Coulomb friction against any hand motion and a little viscous drag. Both
      // are at the rim, so they add to the model's own front-wheel damping rather than replace it.
      const float friction = tuning.beltFrictionNm * std::tanh(handRate / kBeltFrictionRate);
      const float viscous = tuning.beltViscousNmPerRadSec * handRate;
      filtered -= clamp(friction + viscous, -total, total);
    } else {
      const float smooth = clamp(1.0f - std::exp(-2.0f * kPi * kLowPassHertz * dt), 0.0f, 1.0f);
      constant += (target - constant) * smooth;
      filtered = constant;
    }
    // Smooth the change as well as the level: a step of the model's input still moves the wheel over tens of
    // milliseconds instead of kicking it. The impact's shake is added after the filters: it is meant to be felt.
    const float maxStep = std::max(tuning.beltSlewNmPerSec, 1.0f) * dt;
    lastOutput += clamp(filtered - lastOutput, -maxStep, maxStep);
    lastOutput = clamp(lastOutput, -total, total);

    if (!state.active) {
      textureLevel = 0.0f;
      engine = 0.0f;
      haveTravel = false;
    } else if (fresh) {
      const float trigger = textureTrigger(torque, tuning, state);
      textureLevel = std::max(textureLevel, trigger);
    }
    if (state.active) textureLevel = std::max(0.0f, textureLevel - kTextureFallPerSecond * dt);

    // One budget for the constant and the cues: the constant never uses all of it, and the sine magnitudes are
    // only what is left, so a vibration can never clip the self-aligning torque. Everything here is Nm.
    const float dcCap = total * kConstantShare;
    const float dc = clamp(lastOutput + shakeNm, -dcCap, dcCap);
    const float avail = std::max(0.0f, total - std::fabs(dc));
    const float amount = clamp(textureLevel * tuning.texture * softStart, 0.0f, 2.0f);
    const float texturePeak = state.edge ? tuning.kerbNm : tuning.textureNm;
    const float textureNm = std::min(amount * texturePeak * tuning.gain, avail);

    const float engineTarget = clamp(torque.engine * softStart, 0.0f, tuning.engineNm);
    if (state.active) {
      const float smooth = clamp(1.0f - std::exp(-2.0f * kPi * kLowPassHertz * dt), 0.0f, 1.0f);
      engine += (engineTarget - engine) * smooth;
    }
    const float engineNm = std::min(engine * tuning.gain, std::max(0.0f, avail - textureNm));

    const float peak = std::max(tuning.devicePeakTorqueNm, 1.0e-3f);
    FfbOutput output;
    output.constant = clamp(dc / peak, -1.0f, 1.0f);
    output.texture = clamp(textureNm / peak, 0.0f, 1.0f);
    output.textureHz = state.edge ? 58.0f : 42.0f;
    output.engine = clamp(engineNm / peak, 0.0f, 1.0f);
    output.engineHz = torque.engineHz;
    return output;
  }
};

void printFfbDebug(const FfbTorque& torque, const FfbOutput& output, float peakNm, float impactLevel, float landingLevel, float landingFall) {
  const float peak = std::max(peakNm, 1.0e-3f);
  std::printf("ffb: sat %+.2f damp %+.2f fric %+.2f spring %+.2f tex %.2f@%.0fHz eng %.2f@%.0fHz imp %.2f land %.2f (%.1f) const %+.2f Nm\n", torque.sat,
              torque.damping, torque.friction, torque.spring, output.texture * peak, static_cast<double>(output.textureHz), output.engine * peak, static_cast<double>(output.engineHz),
              impactLevel, landingLevel, static_cast<double>(landingFall), output.constant * peak);
}

}  // namespace

WheelFfbSender::WheelFfbSender(FfbDevice& device, const FfbTuning& tuning, FfbWait wait) : device_(device), wait_(wait), tuning_(tuning), thread_([this] { run(); }) {
  const char* debug = std::getenv("KAMATA_FFB_DEBUG");
  debug_ = debug != nullptr && *debug != '\0';   // any value turns the line on (presentation only)
}

WheelFfbSender::~WheelFfbSender() { stop(); }

void WheelFfbSender::post(const FfbState& state) {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (stopping_) return;
    wanted_ = state;
    have_ = true;
    ++posted_;
  }
  wake_.notify_one();
}

void WheelFfbSender::setTuning(const FfbTuning& tuning) {
  const std::lock_guard<std::mutex> lock(mutex_);
  tuning_ = tuning;
}

void WheelFfbSender::settle() {
  std::unique_lock<std::mutex> lock(mutex_);
  settled_.wait(lock, [&] { return !applying_ && applied_ == posted_; });
}

void WheelFfbSender::stop() {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (stopping_) return;
    stopping_ = true;
    wanted_ = FfbState{};
  }
  wake_.notify_one();
  if (thread_.joinable()) thread_.join();
}

void WheelFfbSender::run() {
  std::unique_lock<std::mutex> lock(mutex_);
  auto lastTick = Clock::now();
  auto lastPost = Clock::now();
  auto activeSince = Clock::now();
  auto lastDebug = Clock::now();
  FfbFilters filters;
  SnapshotRates rates;
  LandingGate landingGate;
  DecayShake impact;
  DecayShake landing(0.22f, 8.0f);
  bool lastContact = false;
  bool wasActive = false;
  std::uint64_t applied = 0;
  std::uint64_t lastSeenPost = 0;
  for (;;) {
    if (wait_ != nullptr) {
      lock.unlock();
      wait_(1000);
      lock.lock();
    } else {
      wake_.wait_for(lock, kPeriod, [&] { return stopping_; });
    }
    if (stopping_) break;

    FfbState state = wanted_;
    const FfbTuning tuning = tuning_;
    const bool have = have_;
    const bool fresh = have && posted_ != lastSeenPost;
    if (fresh) {   // a new snapshot: the watchdog and the steering rate run from its arrival
      lastSeenPost = posted_;
      lastPost = Clock::now();
    }
    applied = posted_;
    applying_ = true;
    lock.unlock();

    const auto now = Clock::now();
    const float dt = clamp(static_cast<float>(secondsSince(lastTick, now)), 0.0005f, 0.05f);
    lastTick = now;

    if (!have || secondsSince(lastPost, now) > kWatchdogSeconds) state.active = false;
    if (fresh) rates.update(state, now);

    // A soft start after any quiet stretch: the first half second of a race (and after a menu) ramps in.
    if (!state.active) {
      activeSince = now;
      wasActive = false;
    } else if (!wasActive) {
      activeSince = now;
      wasActive = true;
    }
    const float softStart = state.active ? clamp(static_cast<float>(secondsSince(activeSince, now) / kSoftStartSeconds), 0.0f, 1.0f) : 0.0f;

    // A hit is a rising edge, not a level: latch the snapshot's impact (or the first contact) into a short envelope.
    // A snapshot that stays high for many ticks does not keep the wheel shaking, and an alternating first direction
    // stops a wall from always kicking the same way. A touchdown is its own, heavier envelope, scaled by the fall.
    const float landingAmount = landingGate.step(state, tuning, fresh);
    if (fresh && state.active && softStart > 0.05f) {
      const float hit = state.impact > 0.0f ? clamp(state.impact, 0.0f, 1.0f) : (state.contact && !lastContact ? 0.35f : 0.0f);
      if (hit > 0.05f) impact.trigger(clamp(tuning.impactNm * hit * tuning.gain, 0.0f, tuning.maxTorqueNm) * softStart);
      if (landingAmount > 0.01f) landing.trigger(clamp(landingAmount * tuning.landingNm * tuning.gain, 0.0f, tuning.maxTorqueNm) * softStart);
      lastContact = state.contact;
    }
    if (!state.active) {
      impact.reset();
      landing.reset();
    }
    impact.decay(dt);
    landing.decay(dt);

    const FfbTorque torque = wheelFfbTorque(state, tuning, rates.front);
    const float handRate = state.active ? rates.wheel * (kPi / 180.0f) * tuning.wheelRotationDegrees * 0.5f : 0.0f;
    const FfbOutput output = filters.step(torque, tuning, state, dt, softStart, impact.value() + landing.value(), fresh, handRate);
    device_.apply(output);

    if (debug_ && secondsSince(lastDebug, now) >= 0.5) {   // KAMATA_FFB_DEBUG: what the model is asking for
      lastDebug = now;
      printFfbDebug(torque, output, tuning.devicePeakTorqueNm, impact.level, landing.level, landingGate.lastFall);
    }

    lock.lock();
    applying_ = false;
    if (applied == posted_) {
      applied_ = applied;
      settled_.notify_all();
    }
  }
  lock.unlock();
  device_.apply(FfbOutput{});   // at rest before the thread ends
}

}  // namespace kamata::host
