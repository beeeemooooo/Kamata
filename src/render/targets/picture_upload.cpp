#include "render/targets/picture_upload.h"

#include <algorithm>
#include <cstring>
#include <string>

#include "rhi/error.h"

namespace kamata::render {

PreparedPictures::~PreparedPictures() { retireAll(); }

PreparedPictures::PreparedPictures(PreparedPictures&& other) noexcept
    : device_(other.device_), textures_(std::move(other.textures_)), staging_(std::move(other.staging_)), layouts_(std::move(other.layouts_)) {
  other.device_ = nullptr;
  other.textures_.clear();
  other.staging_ = nullptr;
}

PreparedPictures& PreparedPictures::operator=(PreparedPictures&& other) noexcept {
  if (this == &other) return *this;
  retireAll();
  device_ = other.device_;
  textures_ = std::move(other.textures_);
  staging_ = std::move(other.staging_);
  layouts_ = std::move(other.layouts_);
  other.device_ = nullptr;
  other.textures_.clear();
  other.staging_ = nullptr;
  return *this;
}

// Nothing was submitted that uses the resources: fence 0 frees them at the retire queue's next pass, which is the submit thread's.
void PreparedPictures::retireAll() {
  if (device_ == nullptr) return;
  for (auto& texture : textures_) device_->retire(std::move(texture), 0);
  if (staging_) device_->retire(std::move(staging_), 0);
  textures_.clear();
  staging_ = nullptr;
  device_ = nullptr;
}

std::vector<std::shared_ptr<rhi::Texture>> PreparedPictures::submit(bool wait) {
  std::vector<std::shared_ptr<rhi::Texture>> textures;
  if (device_ == nullptr) return textures;
  rhi::Device& device = *device_;
  rhi::CommandList* cl = device.begin();
  for (std::size_t i = 0; i < textures_.size(); ++i) {
    cl->use(textures_[i].get(), rhi::UseCopyDst);
    cl->copyBufferToTexture(textures_[i].get(), 0, staging_.get(), layouts_[i]);
    cl->use(textures_[i].get(), rhi::UseShaderRead);
  }
  const std::uint64_t fence = device.submit(cl);
  device.retire(std::move(staging_), fence);   // the staging lives until the copies are done
  staging_ = nullptr;
  textures = std::move(textures_);
  textures_.clear();
  device_ = nullptr;
  if (wait) device.wait(fence);
  return textures;
}

PreparedPictures preparePictures(rhi::Device& device, std::span<const PictureView> pictures, const char* name) {
  PreparedPictures prepared;
  if (pictures.empty()) return prepared;
  prepared.layouts_.resize(pictures.size());
  std::uint64_t stagingBytes = 0;
  for (std::size_t i = 0; i < pictures.size(); ++i) {
    const PictureView& picture = pictures[i];
    if (picture.width == 0 || picture.height == 0 || picture.rgba.size() != std::size_t{picture.width} * picture.height * 4) rhi::fail(rhi::kLimitExceeded, (std::string(name) + " " + std::to_string(i) + " is not RGBA8 of its size").c_str(), __FILE__, __LINE__);
    device.copyLayoutChain(rhi::Format::RGBA8Unorm, picture.width, picture.height, 1, stagingBytes, &prepared.layouts_[i]);
    stagingBytes = prepared.layouts_[i].offset + prepared.layouts_[i].bytes;
  }
  rhi::BufferDesc stagingDesc;
  stagingDesc.bytes = std::max<std::uint64_t>(stagingBytes, 16);
  stagingDesc.mem = rhi::Memory::Upload;
  prepared.device_ = &device;   // (from here a throw below retires what was made)
  prepared.staging_ = device.createBuffer(stagingDesc);
  for (std::size_t i = 0; i < pictures.size(); ++i) {
    const PictureView& picture = pictures[i];
    for (std::uint32_t y = 0; y < picture.height; ++y) {
      std::memcpy(prepared.staging_->mapped() + prepared.layouts_[i].offset + std::size_t{prepared.layouts_[i].rowPitch} * y, picture.rgba.data() + std::size_t{picture.width} * 4 * y, std::size_t{picture.width} * 4);
    }
    rhi::TextureDesc d;
    d.fmt = rhi::Format::RGBA8Unorm;
    d.w = picture.width;
    d.h = picture.height;
    d.name = name;
    prepared.textures_.push_back(device.createTexture(d));
  }
  return prepared;
}

std::vector<std::shared_ptr<rhi::Texture>> uploadPictures(rhi::Device& device, std::span<const PictureView> pictures, const char* name) {
  return preparePictures(device, pictures, name).submit(/*wait=*/true);
}

void updatePicture(rhi::Device& device, rhi::Texture& texture, const PictureView& picture) {
  if (picture.width != texture.width() || picture.height != texture.height() || picture.rgba.size() != std::size_t{picture.width} * picture.height * 4) {
    rhi::fail(rhi::kLimitExceeded, "updatePicture: the picture is not RGBA8 of the texture's size", __FILE__, __LINE__);
  }
  rhi::SubresourceLayout layout;
  device.copyLayoutChain(rhi::Format::RGBA8Unorm, picture.width, picture.height, 1, 0, &layout);
  rhi::BufferDesc stagingDesc;
  stagingDesc.bytes = std::max<std::uint64_t>(layout.offset + layout.bytes, 16);
  stagingDesc.mem = rhi::Memory::Upload;
  const auto staging = device.createBuffer(stagingDesc);
  for (std::uint32_t y = 0; y < picture.height; ++y) {
    std::memcpy(staging->mapped() + layout.offset + std::size_t{layout.rowPitch} * y, picture.rgba.data() + std::size_t{picture.width} * 4 * y, std::size_t{picture.width} * 4);
  }
  rhi::CommandList* cl = device.begin();
  cl->use(&texture, rhi::UseCopyDst);
  cl->copyBufferToTexture(&texture, 0, staging.get(), layout);
  cl->use(&texture, rhi::UseShaderRead);
  device.wait(device.submit(cl));
}

}  // namespace kamata::render
