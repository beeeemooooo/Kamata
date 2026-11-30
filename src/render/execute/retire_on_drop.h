#pragma once
// An RHI object that goes to the device's retire queue, at a fence value, when this handle is dropped or reassigned (any thread: `rhi::Device::retire` with a fence is thread-safe). For an owner that must choose when
// a big free lands (a scene's 128 MiB copy ring: about 16 ms in the driver) without managing the object and its fence by hand.
#include <cstdint>
#include <memory>
#include <utility>

#include "rhi/gpu.h"

namespace kamata::render {

class RetireOnDrop {
 public:
  RetireOnDrop() = default;
  RetireOnDrop(rhi::Device& device, std::shared_ptr<rhi::Object> object, std::uint64_t fence) : device_(&device), object_(std::move(object)), fence_(fence) {}
  ~RetireOnDrop() { release(); }
  RetireOnDrop(RetireOnDrop&& other) noexcept : device_(other.device_), object_(std::move(other.object_)), fence_(other.fence_) { other.object_ = nullptr; }
  RetireOnDrop& operator=(RetireOnDrop&& other) noexcept {
    if (this != &other) {
      release();
      device_ = other.device_;
      object_ = std::move(other.object_);
      fence_ = other.fence_;
      other.object_ = nullptr;
    }
    return *this;
  }
  RetireOnDrop(const RetireOnDrop&) = delete;
  RetireOnDrop& operator=(const RetireOnDrop&) = delete;

  explicit operator bool() const { return object_ != nullptr; }
  std::uint64_t fence() const { return fence_; }
  // The object as a buffer, to be used again, the handle emptied (nothing retired); null when empty or not a buffer.
  std::shared_ptr<rhi::Buffer> takeBuffer() {
    auto buffer = std::dynamic_pointer_cast<rhi::Buffer>(object_);
    if (buffer != nullptr) object_ = nullptr;
    return buffer;
  }
  // Retires now (nothing when empty).
  void release() {
    if (object_ != nullptr && device_ != nullptr) device_->retire(std::move(object_), fence_);
    object_ = nullptr;
  }

 private:
  rhi::Device* device_ = nullptr;
  std::shared_ptr<rhi::Object> object_;
  std::uint64_t fence_ = 0;
};

}  // namespace kamata::render
