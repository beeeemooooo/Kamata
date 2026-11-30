#include "render/execute/readback.h"

#include <cstring>

#include "rhi/error.h"

namespace kamata::render {

std::vector<std::uint8_t> readTexture(rhi::Device& device, rhi::Texture& texture) {
  const rhi::FormatInfo info = rhi::formatInfo(texture.desc().fmt);
  if (info.blockBytes == 0 || info.compressed || info.depth) rhi::fail(rhi::kLimitExceeded, "readTexture: the format cannot be read back as rows", __FILE__, __LINE__);
  const std::uint32_t width = texture.width(), height = texture.height();
  const rhi::SubresourceLayout layout = device.copyLayout(texture.desc().fmt, width, height, 0);
  rhi::BufferDesc desc;
  desc.bytes = layout.offset + layout.bytes;
  desc.mem = rhi::Memory::Readback;
  const auto buffer = device.createBuffer(desc);
  rhi::CommandList* cl = device.begin();
  cl->use(&texture, rhi::UseCopySrc);
  cl->copyTextureToBuffer(buffer.get(), layout, &texture);
  device.wait(device.submit(cl));
  const std::size_t rowBytes = std::size_t{width} * info.blockBytes;
  std::vector<std::uint8_t> out(rowBytes * height);
  for (std::uint32_t y = 0; y < height; ++y) std::memcpy(out.data() + rowBytes * y, buffer->mapped() + layout.offset + std::size_t{layout.rowPitch} * y, rowBytes);
  return out;
}

float halfToFloat(std::uint16_t half) {
  const std::uint32_t sign = (half >> 15) & 1u, exponent = (half >> 10) & 0x1Fu, mantissa = half & 0x3FFu;
  float magnitude;
  if (exponent == 0) {
    magnitude = static_cast<float>(mantissa) * (1.0f / 16777216.0f);  // subnormal: mantissa * 2^-24
  } else if (exponent == 31) {
    magnitude = mantissa == 0 ? 3.4e38f : 0.0f;  // infinity held at the largest float; a NaN is nothing
  } else {
    float scale = 1.0f;
    for (std::uint32_t e = exponent; e > 15; --e) scale *= 2.0f;
    for (std::uint32_t e = exponent; e < 15; ++e) scale *= 0.5f;
    magnitude = (1.0f + static_cast<float>(mantissa) * (1.0f / 1024.0f)) * scale;
  }
  return sign != 0 ? 0.0f - magnitude : magnitude;
}

std::vector<std::uint8_t> readColourRgba8(rhi::Device& device, rhi::Texture& colour) {
  if (colour.desc().fmt != rhi::Format::RGBA16F) rhi::fail(rhi::kLimitExceeded, "readColourRgba8: the texture is not RGBA16F", __FILE__, __LINE__);
  const std::vector<std::uint8_t> raw = readTexture(device, colour);
  std::vector<std::uint8_t> out(raw.size() / 2);
  for (std::size_t i = 0; i < out.size(); ++i) {
    std::uint16_t half;
    std::memcpy(&half, raw.data() + 2 * i, 2);
    float v = halfToFloat(half);
    v = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    out[i] = static_cast<std::uint8_t>(v * 255.0f + 0.5f);
  }
  return out;
}

}  // namespace kamata::render
