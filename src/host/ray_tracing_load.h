#pragma once
// The one ray-tracing decision of a race scene's load (K9; the lead's review of RT1, B1): made once, here, from the player's settings, the scene and the device's caps, and given to both halves (the frame builder, which then
// carries the record in its frames, and the scene's GPU side, which builds the structures), so that they cannot disagree. The one helper every path calls (the window's first race, the race swap, --deterministic, --shot and the
// pause shot). A device without ray queries degrades to off with one line saying why, in a run a player plays; a run nobody plays (`refuseDowngrade`: its hashes and pictures are of what its command line asked for) fails instead.
#include <cstdio>
#include <string>

#include "core/contract.h"
#include "core/outcome.h"
#include "host/frame_builder.h"
#include "render/frame/frame_recorder.h"

namespace kamata::host {

inline core::Outcome<render::RtOptions> chooseRayTracingFor(FrameBuilder& frames, bool deviceHasRayQuery, bool refuseDowngrade) {
  const char* downgrade = nullptr;
  const render::RtOptions options = frames.chooseRayTracing(deviceHasRayQuery, &downgrade);
  if (downgrade != nullptr && refuseDowngrade) return core::Outcome<render::RtOptions>::failure(std::string(downgrade) + ": --ray-shadows, --ray-reflections and --rt-lighting are not dropped in a run that must be reproducible");
  if (downgrade != nullptr) std::printf("%s\n", downgrade);
  return core::Outcome<render::RtOptions>::success(options);
}

// With ray-traced reflections on, the scene's pictures on the GPU hold the mip levels the decision made (K9 RT3): the recorder uploads the scene when it is made, so the decision must come first. Said on the output (a test reads
// the line) and a contract violation when the GPU holds fewer levels than the builder's scene. Call after the recorder is made and before `releaseTexels` (the levels stay after it).
inline void checkReflectionMipsUploaded(const render::FrameRecorder& recorder, const FrameBuilder& frames, const render::RtOptions& options) {
  if (!options.enabled || !options.reflections) return;
  std::uint64_t expected = 0;
  for (const render::SceneTexture& texture : frames.scene().textures) expected += texture.levels.size();
  const std::uint64_t held = recorder.sceneTextureLevels();
  std::printf("ray-traced reflections: the scene's pictures hold %llu mip levels on the GPU, %llu in the scene\n", static_cast<unsigned long long>(held), static_cast<unsigned long long>(expected));
  if (held != expected) core::contractViolation("the scene was uploaded before its ray-traced reflections' mip levels were made");
}

}  // namespace kamata::host
