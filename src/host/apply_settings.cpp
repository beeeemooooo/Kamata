#include "host/apply_settings.h"

#include <cstdlib>
#include <thread>

namespace kamata::host {

namespace {

// The wheel's mapping from the ini's flat keys (host/player_settings.h) to the input layer's config.
WheelConfig wheelConfigOf(const PlayerSettings& s) {
  WheelConfig w;
  w.enabled = s.wheel;
  w.deviceName = s.wheelDevice;
  w.pedalDeviceName = s.pedalDevice;
  w.steeringAxis = s.wheelAxis;
  w.throttleAxis = s.throttleAxis;
  w.brakeAxis = s.brakeAxis;
  w.clutchAxis = s.clutchAxis;
  w.pedalsOnWheel = s.pedalsOnWheel;
  w.invertSteering = s.wheelInvert;
  w.invertThrottle = s.throttleInvert;
  w.invertBrake = s.brakeInvert;
  w.deadzone = s.wheelDeadzone;
  w.linearity = s.wheelLinearity;
  w.range = s.wheelRange;
  w.steeringMin = s.wheelMin;
  w.steeringMax = s.wheelMax;
  w.steeringCentre = s.wheelCentre;
  w.throttleMin = s.throttleMin;
  w.throttleMax = s.throttleMax;
  w.brakeMin = s.brakeMin;
  w.brakeMax = s.brakeMax;
  w.buttons = s.wheelButtons;
  return w;
}

FfbTuning ffbTuningOf(const PlayerSettings& s) {
  FfbTuning f;
  f.gain = s.ffbGain;
  f.maxTorque = s.ffbMaxTorque;
  f.sat = s.ffbSat;
  f.damping = s.ffbDamping;
  f.friction = s.ffbFriction;
  f.spring = s.ffbSpring;
  f.texture = s.ffbTexture;
  f.impactStrength = s.ffbImpact;
  f.landingStrength = s.ffbLanding;
  f.engine = s.ffbEngine;
  f.understeer = s.ffbUndersteer;
  // A named preset is a starting point for all of them (the component keys are its fallback's, so they are ignored
  // while one is chosen; `custom` uses them). These numbers are what the first hardware session starts from.
  if (s.ffbPreset == "arcade") {
    f.gain = 0.30f;
    f.maxTorque = 0.30f;
    f.sat = 1.0f;
    f.damping = 0.5f;
    f.friction = 0.3f;
    f.spring = 0.6f;
    f.texture = 0.5f;
    f.impactStrength = 0.8f;
    f.landingStrength = 0.8f;
    f.engine = 0.1f;
    f.understeer = 0.5f;
  } else if (s.ffbPreset == "direct-drive-soft") {
    f.gain = 0.25f;
    f.maxTorque = 0.25f;
    f.sat = 0.8f;
    f.damping = 0.4f;
    f.friction = 0.2f;
    f.spring = 0.3f;
    f.texture = 0.3f;
    f.impactStrength = 0.5f;
    f.landingStrength = 0.5f;
    f.engine = 0.05f;
    f.understeer = 0.5f;
  } else if (s.ffbPreset == "direct-drive-firm") {
    f.gain = 0.45f;
    f.maxTorque = 0.5f;
    f.sat = 1.2f;
    f.damping = 0.8f;
    f.friction = 0.45f;
    f.spring = 0.5f;
    f.texture = 0.7f;
    f.impactStrength = 1.0f;
    f.landingStrength = 1.0f;
    f.engine = 0.15f;
    f.understeer = 0.7f;
  }
  return f;
}

}  // namespace

void applyPlayerSettings(RaceOptions& o, const PlayerSettings& settings, const GivenOnCommandLine& given) {
  if (!o.playedByHand()) return;
  if (!given.threads) o.threads = settings.threads == kAutomaticThreads ? automaticThreads(std::thread::hardware_concurrency()) : settings.threads;
  if (!o.fastForward) {   // a fast-forward run paces nothing: the ini's rate and vrr would contradict it
    if (!given.rate) o.rate = settings.rate;
    if (!given.vrr) o.vrr = settings.vrr;
  }
  if (!given.adapter) o.adapter = settings.adapter;
  o.fullScreenMode = settings.fullScreenMode;   // the ini's alone (no command-line switch); it matters only when the window is full screen, at the start or after Alt+Enter
  if (!given.sound) o.sound = settings.sound;
  if (!given.rumble) o.rumble = settings.rumble;
  if (!given.padLayout) o.padLayout = settings.padLayout;
  if (!given.extraChaseCamera) o.extraChaseCamera = settings.extraChaseCamera;
  if (!given.drawDistance) o.view.drawDistance = settings.view.drawDistance;
  o.wheel = wheelConfigOf(settings);   // no command-line switch: the ini and the environment alone
  o.ffb = settings.ffb;
  o.ffbTuning = ffbTuningOf(settings);
  // K9's options: only here, so a run nobody plays (the early return above) never has them from the ini.
  if (!o.fastForward) {   // a fast-forward run is nobody's to look at: the K9 keys are not the ini's there, as in a run nobody plays
    if (!given.rayShadows) o.rayShadows = settings.rayShadows;
    if (!given.rayReflections) o.rayReflections = settings.rayReflections;
    if (!given.lighting) o.lighting = settings.lighting;
    if (!given.antiAliasing && !given.temporal) {   // anti_aliasing names both; a switch for either wins over the whole key
      o.antiAliasing = settings.antiAliasing;
      o.temporal = settings.temporal;
    }
    if (!given.frameLatency && settings.frameLatency != FrameLatencySetting::Auto) o.frameLatency = {settings.frameLatency, FrameLatencySource::Ini};   // auto stays the default's
  }
  if (!given.size) {
    o.width = settings.windowWidth;
    o.height = settings.windowHeight;
    if (!given.fullScreen) o.fullScreen = settings.fullScreen;   // with a size of its own the run is a window, as the parse decided
  }
}

void carryGraphicsChoices(const RaceOptions& options, render::Settings& settings) {
  settings.rayShadows = options.rayShadows;
  settings.rayReflections = options.rayReflections;
  settings.lighting = options.lighting;
}

render::AntiAliasing carriedAntiAliasing(const RaceOptions& options) {
  return options.vendorAntiAliasingAllowed() ? options.antiAliasing : render::AntiAliasing::Taa;
}

}  // namespace kamata::host
