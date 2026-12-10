#pragma once
// The BC7 encoder on the GPU (shaders/bc7_encode.hlsl): the colour of RGBA8 levels as BC7 blocks whose alpha decodes to exactly 255, the layout `render::compressTexture` gives (16 bytes a block,
// rows of blocks packed). The alpha plane is the CPU's (it is the texels' own bytes).
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "rhi/gpu.h"

namespace kamata::render {

struct SceneTextureLevel;

class Bc7GpuEncoder {
 public:
  // Makes the pipeline (any thread: `computePipeline` is). Throws rhi::Error when the device refuses it.
  explicit Bc7GpuEncoder(rhi::Device& device);
  ~Bc7GpuEncoder();
  Bc7GpuEncoder(const Bc7GpuEncoder&) = delete;
  Bc7GpuEncoder& operator=(const Bc7GpuEncoder&) = delete;

  // The blocks of each of `levels` (RGBA8, `texels` holding width x height words), in submissions of a bounded number of blocks, each waited for. The device's submit thread (the encoder's own
  // device, `DeviceTextureEncoder`, or a test's); never inside a frame's list.
  std::vector<std::vector<std::uint8_t>> encodeNow(std::span<const SceneTextureLevel* const> levels);
  // The blocks of one level at most (one dispatch's 65535 groups of BC7_GROUP_SIZE blocks: over 8192 x 8192). A larger level is refused (std::invalid_argument).
  static constexpr std::uint64_t kMaxLevelBlocks = 65535ull * 64;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
