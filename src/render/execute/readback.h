#pragma once
// Reading a drawn texture back to the CPU (blocking), for the tools, the tests and `--shot` (the host writes the file; a swap chain buffer is an RGBA8 texture and goes through it). The
// values are converted with plain arithmetic, so the same texels give the same bytes on every compiler.
#include <cstdint>
#include <vector>

#include "rhi/gpu.h"

namespace kamata::render {

// Mip 0 of `texture` as tightly packed rows (width times the format's texel bytes), after waiting for everything submitted so far. The texture is
// left in the copy-source state; the next use() of it transitions it back. Throws rhi::Error for a device failure or a compressed or depth format.
std::vector<std::uint8_t> readTexture(rhi::Device& device, rhi::Texture& texture);

// A half-precision float as a float (the conversions of the RHI's RGBA16F, RG16F and R8 targets).
float halfToFloat(std::uint16_t half);

// An RGBA16F texture as RGBA8 (each channel clamped to 0..1 and rounded), the form a picture is written in.
std::vector<std::uint8_t> readColourRgba8(rhi::Device& device, rhi::Texture& colour);

}  // namespace kamata::render
