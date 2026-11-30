#pragma once
// Pictures that are made once at load and sampled for the life of a pass (the HUD's sheets, the logo's images): RGBA8 texels on the CPU uploaded to textures in the shader-read state
// with one staging buffer and one copy list, waited for. One place for the staging layout, so that a pass does not repeat it.
//
// The upload is two parts, so that the part that costs (the texels copied into the staging buffer, the textures made: 15 ms for the opening cinematic's cards) can run on a loader thread while the frames go on:
// `preparePictures` (any thread) and `PreparedPictures::submit` (the submit thread: one copy list). `uploadPictures` is both, then waits.
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "render/picture_view.h"
#include "rhi/gpu.h"

namespace kamata::render {

// The textures of a set of pictures made and their texels in a staging buffer, the copies not yet recorded. Movable, not copyable. Dropped before `submit` (a load that was abandoned), whatever the thread, it gives its
// resources to the device's retire queue at fence 0 (nothing was submitted that uses them), so that nothing of the RHI is released off the submit thread.
class PreparedPictures {
 public:
  PreparedPictures() = default;
  ~PreparedPictures();
  PreparedPictures(PreparedPictures&& other) noexcept;
  PreparedPictures& operator=(PreparedPictures&& other) noexcept;
  PreparedPictures(const PreparedPictures&) = delete;
  PreparedPictures& operator=(const PreparedPictures&) = delete;

  bool empty() const { return textures_.empty(); }
  std::size_t size() const { return textures_.size(); }

  // Records and submits the copies (submit thread) and returns the textures, in the shader-read state; the staging buffer goes to the retire queue at the copies' fence. With `wait` the call returns when the GPU has done them
  // (`uploadPictures`' contract); without, the passes that sample the textures follow the copies on the queue. Leaves this object empty. Throws rhi::Error for a device failure.
  std::vector<std::shared_ptr<rhi::Texture>> submit(bool wait);

 private:
  friend PreparedPictures preparePictures(rhi::Device& device, std::span<const PictureView> pictures, const char* name);
  void retireAll();

  rhi::Device* device_ = nullptr;
  std::vector<std::shared_ptr<rhi::Texture>> textures_;
  std::shared_ptr<rhi::Buffer> staging_;
  std::vector<rhi::SubresourceLayout> layouts_;
};

// The first part of `uploadPictures`: any thread (`createBuffer` and `createTexture` are safe from other threads). Throws rhi::Error for a picture that is not RGBA8 of its size or a device failure.
PreparedPictures preparePictures(rhi::Device& device, std::span<const PictureView> pictures, const char* name);

// One texture per picture (RGBA8Unorm, no mip chain, shader-read), in order. Throws rhi::Error for a picture that is not RGBA8 of its size or a device failure. `name` is the textures' debug name.
std::vector<std::shared_ptr<rhi::Texture>> uploadPictures(rhi::Device& device, std::span<const PictureView> pictures, const char* name);

// Writes `picture` over `texture` (made by `uploadPictures` with a picture of the same size), through a staging buffer and one copy list, waited for, and leaves it in the shader-read state. The caller has seen to it
// that no list still reading the texture is in flight (the descriptors that name it stay valid). Throws rhi::Error for a picture that is not RGBA8 of the texture's size or a device failure.
void updatePicture(rhi::Device& device, rhi::Texture& texture, const PictureView& picture);

}  // namespace kamata::render
