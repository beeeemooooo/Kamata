#include "host/apply_settings.h"

#include <cstdlib>
#include <thread>

namespace kamata::host {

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
