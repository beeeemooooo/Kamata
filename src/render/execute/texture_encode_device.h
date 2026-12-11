#pragma once
// The scene textures' BC7 encoder on the GPU for a load (render/texture_codec/texture_codec.h `TextureEncoder`): a device of its own on the run's adapter, made at the first texture it is asked to
// encode (a load whose textures are all in the store never makes it) and freed at the end of that load's encoding, so that a loader thread submits and waits on it without touching the frames' device, which belongs to
// the submit thread (rhi/gpu.h, Threads). One load encodes at a time (a menu set's build and a race's load share it, one after the other).
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "render/texture_codec/texture_codec.h"
#include "rhi/gpu.h"

namespace kamata::render {

class Bc7GpuEncoder;

class DeviceTextureEncoder final : public TextureEncoder {
 public:
  // `adapter`: the frames' device's (`rhi::DeviceOptions::adapter`), so the encode runs on the same GPU. Makes nothing yet.
  explicit DeviceTextureEncoder(std::string adapter);
  ~DeviceTextureEncoder() override;
  DeviceTextureEncoder(const DeviceTextureEncoder&) = delete;
  DeviceTextureEncoder& operator=(const DeviceTextureEncoder&) = delete;

  // Makes the device at the first call. Throws what the device, the pipeline or an encode threw; once it has, every later call throws again (std::runtime_error) without a second try.
  std::vector<std::vector<std::uint8_t>> encodeColour(std::span<const SceneTextureLevel* const> levels) override;
  // Frees the device (owner 2026-12-10: its ~33 MiB of the Deck's video memory are not kept for a run's later frames); the next miss makes it again. A load that overlaps another's may free it between
  // the other's calls: that one makes it again at its next call.
  void loadDone() override;
  std::uint64_t maxLevelBlocks() const override;

 private:
  void free() noexcept;   // (the mutex held)
  std::string adapter_;
  std::mutex mutex_;
  std::unique_ptr<rhi::Device> device_;
  std::unique_ptr<Bc7GpuEncoder> encoder_;
  std::optional<std::string> failed_;   // why the device, the pipeline or an encode failed
};

}  // namespace kamata::render
