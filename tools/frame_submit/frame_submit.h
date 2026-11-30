#pragma once
// One command stream drawn on its own: begin a command list, record the stream, submit. For the tools and the GPU tests (D71: the executor itself only
// records into a list the caller owns, which is what the presenter composes with its other passes). Returns the fence value the GPU reaches after
// the frame; the caller waits for it.
#include <cstdint>

#include "core/outcome.h"
#include "render/execute/executor.h"
#include "rhi/gpu.h"

namespace kamata::tool {

inline core::Outcome<std::uint64_t> submitStream(rhi::Device& device, render::Executor& executor, const render::CommandStream& stream, const render::SceneTargets& targets, unsigned slot = 0) {
  using Result = core::Outcome<std::uint64_t>;
  if (auto s = executor.check(stream); !s.ok()) return Result::failure(s.error);
  rhi::CommandList* cl = device.begin();
  if (auto s = executor.record(*cl, stream, targets, slot); !s.ok()) {
    device.submit(cl);  // an empty list: begin() handed it out, so it goes back
    return Result::failure(s.error);
  }
  return Result::success(device.submit(cl));
}

}  // namespace kamata::tool
