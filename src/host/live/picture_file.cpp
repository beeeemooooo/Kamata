#include "host/live/picture_file.h"

#include <vector>

#include "core/hash.h"
#include "core/png_writer.h"
#include "render/execute/readback.h"

namespace kamata::host::live {

core::Outcome<std::uint64_t> writePicture(rhi::Device& device, rhi::Texture& target, std::uint32_t width, std::uint32_t height, const std::string& path) {
  const std::vector<std::uint8_t> image = render::readTexture(device, target);
  if (const core::Status written = core::writePng(path, width, height, image); !written.ok()) return core::Outcome<std::uint64_t>::failure(written.error);
  return core::Outcome<std::uint64_t>::success(core::fnv1a64(image.data(), image.size()));
}

}  // namespace kamata::host::live
