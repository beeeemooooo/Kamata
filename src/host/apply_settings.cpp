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

// The component percentages' Nm bases: 100% is the `direct-drive` preset on a ~5 Nm base (FfbTuning's defaults).
const FfbTuning kBase{};
const float kSatNm = kBase.satNm;
const float kDampingNm = kBase.dampingNm;
const float kFrictionNm = kBase.frictionNm;
const float kSpringNm = kBase.springNm;
const float kImpactNm = kBase.impactNm;
const float kLandingNm = kBase.landingNm;
const float kEngineNm = kBase.engineNm;
const float kTextureNm = kBase.textureNm;
const float kKerbNm = kBase.kerbNm;

// The direct-drive presets: the model's own peaks scaled as a whole, so the balance between the SAT, the spring and
// the effects stays the same and only the strength changes. `firm` also leans a little more on the SAT and effects.
void directDrive(FfbTuning& f, float scale, float maxTorqueNm) {
  f.gain = 1.0f;
  f.maxTorqueNm = maxTorqueNm;
  f.satNm = kSatNm * scale;
  f.dampingNm = kDampingNm * scale;
  f.frictionNm = kFrictionNm;
  f.springNm = kSpringNm * scale;
  f.texture = 1.0f;
  f.impactNm = kImpactNm * scale;
  f.landingNm = kLandingNm * scale;
  f.engineNm = kEngineNm * scale;
  f.understeer = 0.6f;
}

FfbTuning ffbTuningOf(const PlayerSettings& s) {
  FfbTuning f;
  f.gain = s.ffbGain;
  f.devicePeakTorqueNm = s.ffbDevicePeakTorqueNm;
  f.maxTorqueNm = s.ffbMaxTorqueNm;
  f.satNm = s.ffbSat * kSatNm;
  f.dampingNm = s.ffbDamping * kDampingNm;
  f.frictionNm = s.ffbFriction * kFrictionNm;
  f.springNm = s.ffbSpring * kSpringNm;
  f.texture = s.ffbTexture;
  f.textureNm = kTextureNm;
  f.kerbNm = kKerbNm;
  f.impactNm = s.ffbImpact * kImpactNm;
  f.landingNm = s.ffbLanding * kLandingNm;
  f.engineNm = s.ffbEngine * kEngineNm;
  f.understeer = s.ffbUndersteer;
  f.satInvert = s.ffbSatInvert;
  f.wheelRotationDegrees = s.ffbWheelRotationDegrees;
  f.wheelProfile = s.ffbWheelProfile;
  f.direction = s.ffbDirection;
  // A named preset is a starting point for all of them (the component keys are its fallback's, so they are ignored
  // while one is chosen; `custom` uses them). The old arcade-belt names map to their direct-drive equivalents.
  if (s.ffbPreset == "direct-drive" || s.ffbPreset == "arcade-belt" || s.ffbPreset == "arcade" || s.ffbPreset == "dd-native") {
    directDrive(f, 1.0f, 5.0f);
  } else if (s.ffbPreset == "direct-drive-soft" || s.ffbPreset == "arcade-belt-safe") {
    directDrive(f, 0.65f, 3.5f);
  } else if (s.ffbPreset == "direct-drive-firm") {
    directDrive(f, 1.25f, 5.0f);
    f.understeer = 0.7f;
  }
  return f;
}

}  // namespace

void applyPlayerSettings(RaceOptions& o, const PlayerSettings& settings, const GivenOnCommandLine& given, bool vendorUpscalers) {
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
    if (!given.textureFiltering) o.textureFiltering = settings.textureFiltering;
    if (!given.textureCompression) o.textureCompression = settings.textureCompression;
    if (!given.lighting) o.lighting = settings.lighting;
    if (!given.antiAliasing && !given.temporal) {   // anti_aliasing names both; a switch for either wins over the whole key
      o.antiAliasing = vendorUpscalers || settings.antiAliasing == render::AntiAliasing::Taa ? settings.antiAliasing : render::AntiAliasing::Taa;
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
  settings.textureFiltering = options.textureFiltering;
  settings.textureCompression = options.textureCompression;
  settings.lighting = options.lighting;
}

void useGraphicsChoice(RaceOptions& options, GraphicsChoice which, bool on) {
  switch (which) {
    case GraphicsChoice::TextureFiltering: options.textureFiltering = on; break;
    case GraphicsChoice::TextureCompression: options.textureCompression = on; break;
    case GraphicsChoice::RayShadows: options.rayShadows = on; break;
    case GraphicsChoice::RayReflections: options.rayReflections = on; break;
    case GraphicsChoice::Lighting: options.lighting = on ? render::Lighting::Rt : render::Lighting::Game; break;
  }
}

render::AntiAliasing carriedAntiAliasing(const RaceOptions& options) {
  return options.vendorAntiAliasingAllowed() ? options.antiAliasing : render::AntiAliasing::Taa;
}

}  // namespace kamata::host
