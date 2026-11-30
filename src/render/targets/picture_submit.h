#pragma once
// A picture recorded and submitted by itself (a screen outside the race: the Namco logo's field, a screen's draw list): the command list is begun, the caller records into it, the output gets its last
// use and the list is submitted, as far as it was recorded when the record failed. `PictureSlots` adds the ring of primitive buffers such a pass keeps for the pictures in flight: a picture waits for
// the GPU to be done with its slot before it records into it. One place for both, so a recorder does not repeat them.
#include <cstdint>
#include <vector>

#include "core/outcome.h"
#include "core/status.h"
#include "rhi/gpu.h"

namespace kamata::render {

// `record(cl)` records the picture and returns its status. Returns the fence value the GPU reaches after the picture.
template <typename Record>
core::Outcome<std::uint64_t> submitPicture(rhi::Device& device, rhi::Texture& output, std::uint32_t finalUse, Record&& record, std::uint64_t* fenceOut = nullptr) {
  rhi::CommandList* cl = device.begin();
  const core::Status status = record(*cl);
  if (status.ok()) cl->use(&output, finalUse);
  const std::uint64_t fence = device.submit(cl);   // begun, so it goes back as far as it was recorded
  if (fenceOut != nullptr) *fenceOut = fence;
  if (!status.ok()) return core::Outcome<std::uint64_t>::failure(status.error);
  return core::Outcome<std::uint64_t>::success(fence);
}

class PictureSlots {
 public:
  PictureSlots(rhi::Device& device, unsigned slots) : device_(device), fences_(slots, 0) {}

  std::uint64_t pictures() const { return pictures_; }   // pictures submitted without a failure

  // `record(cl, slot)` records the picture with the primitive buffer of `slot`. A picture that fails keeps its slot for the next.
  template <typename Record>
  core::Outcome<std::uint64_t> submit(rhi::Texture& output, std::uint32_t finalUse, Record&& record) {
    const unsigned slot = static_cast<unsigned>(pictures_ % fences_.size());
    device_.wait(fences_[slot]);   // the GPU is done with this slot's primitives
    auto fence = submitPicture(device_, output, finalUse, [&](rhi::CommandList& cl) { return record(cl, slot); }, &fences_[slot]);
    if (fence.ok()) ++pictures_;
    return fence;
  }

 private:
  rhi::Device& device_;
  std::vector<std::uint64_t> fences_;   // the last picture to use each slot's primitive buffer
  std::uint64_t pictures_ = 0;          // the slot of the next picture is this modulo the slots
};

}  // namespace kamata::render
