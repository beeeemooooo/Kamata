#pragma once
// The picture of the first shot in the status report's dissolve (playtest 4, O1) and the pass that lays it over the second (ours, `MenuOverPass` (opaque picture)): the recorder owns the scratch target a scene picture is drawn into
// (`FrameRecorder::record` of the first shot's stream, with `UseShaderRead`), made for the output's size at its first use and again when the size changes (after the GPU has finished with the old), and records the blend
// over the output (the second shot's picture, already drawn) as a list of its own. Not thread safe: the submit thread's.
#include <cstdint>
#include <memory>

#include "core/outcome.h"
#include "rhi/gpu.h"

namespace kamata::render {

class DissolveRecorder {
 public:
  explicit DissolveRecorder(rhi::Device& device);
  ~DissolveRecorder();
  DissolveRecorder(const DissolveRecorder&) = delete;
  DissolveRecorder& operator=(const DissolveRecorder&) = delete;

  // The scratch target for pictures of `width` x `height` (RGBA8, a render target and sampled); the same one until the size changes.
  rhi::Texture& scratch(std::uint32_t width, std::uint32_t height);

  // Lays the scratch picture over `output` with `alpha` (0 to 1) and gives `output` `finalUse`. Returns the fence value the GPU reaches. Fails, with nothing drawn, for an alpha or an output the pass refuses, or
  // before any `scratch`.
  core::Outcome<std::uint64_t> blend(rhi::Texture& output, float alpha, std::uint32_t finalUse);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
