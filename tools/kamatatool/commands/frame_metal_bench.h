#pragma once
#include <cstdint>

#include "render/execute/executor.h"
#include "render/targets/scene_targets.h"
#include "render/frontend/command_stream.h"
#include "rhi/gpu.h"

namespace kamata::tool {

// `frame-draw --gpu-bench N`, Metal only (K13 slice 7; compiled only where KAMATA_RHI_METAL is defined): the GPU time of the frame, from the command buffer's own start and end times through the
// Metal test hooks (gpu.h's scopes are empty on Metal). `metalBenchStart` is called once the device exists, before the first submit; `metalBench` after the first frame was submitted and
// waited for: it prints the first frame's GPU time, then the medians of `iterations` more frames (record CPU, GPU, submit to wait), the passes (command encoders) of a frame and the descriptor heap's live entries.
void metalBenchStart(rhi::Device& gpu);
int metalBench(rhi::Device& gpu, render::Executor& executor, const render::CommandStream& stream, const render::SceneTargets& targets, std::uint32_t iterations);

}  // namespace kamata::tool
