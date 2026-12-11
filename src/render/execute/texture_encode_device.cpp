#include "render/execute/texture_encode_device.h"

#include <stdexcept>
#include <utility>

#include "render/execute/bc7_gpu_encoder.h"

namespace kamata::render {

DeviceTextureEncoder::DeviceTextureEncoder(std::string adapter) : adapter_(std::move(adapter)) {}

DeviceTextureEncoder::~DeviceTextureEncoder() { free(); }

void DeviceTextureEncoder::free() noexcept {
  encoder_.reset();   // (its buffers and pipeline go to the device's retire queue; every submission was waited for)
  if (device_) device_->flushForTeardown();
  device_.reset();
}

std::uint64_t DeviceTextureEncoder::maxLevelBlocks() const { return Bc7GpuEncoder::kMaxLevelBlocks; }

void DeviceTextureEncoder::loadDone() {
  const std::lock_guard lock(mutex_);
  free();
}

std::vector<std::vector<std::uint8_t>> DeviceTextureEncoder::encodeColour(std::span<const SceneTextureLevel* const> levels) {
  const std::lock_guard lock(mutex_);
  if (failed_) throw std::runtime_error(*failed_);
  if (!encoder_) {
    try {
      rhi::DeviceOptions options;
      options.adapter = adapter_;
      device_ = rhi::Device::create(rhi::builtBackend(), options);
      encoder_ = std::make_unique<Bc7GpuEncoder>(*device_);
    } catch (const std::exception& e) {
      failed_ = std::string("the encoder's device: ") + e.what();
      encoder_.reset();
      device_.reset();
      throw std::runtime_error(*failed_);
    }
  }
  try {
    return encoder_->encodeNow(levels);
  } catch (const std::exception& e) {
    failed_ = std::string("the encoder: ") + e.what();   // (a device lost or out of memory: later loads encode on the processor, without trying it again)
    throw;
  }
}

}  // namespace kamata::render
