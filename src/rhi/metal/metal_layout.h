// rhi/metal/metal_layout.h -- the layout of a texture's mips in a buffer for copies (K13 phase 2). Portable C++: no Metal type, so it is checked on its own.
//
// Metal needs less than Direct3D 12 here (any row pitch that is a multiple of the block row, any offset a multiple of the texel size), but the
// numbers of the Direct3D 12 backend are kept: a row a multiple of 256 bytes, a placement a multiple of 512, so the callers' arithmetic (the
// loaders' staging sizes) is the same on both backends.
#pragma once

#include "rhi/gpu.h"

namespace kamata::rhi::metal {

constexpr uint64_t kPlacementAlignment = 512;
constexpr uint32_t kRowPitchAlignment = 256;

// Throws rhi::Error for a depth format (the renderer reads depth through a shader view; it has no copy layout, as on Direct3D 12).
SubresourceLayout layoutOne(Format f, uint32_t w, uint32_t h, uint64_t baseOffset);
void layoutChain(Format f, uint32_t w, uint32_t h, uint32_t levels, uint64_t baseOffset, SubresourceLayout *out);

} // namespace kamata::rhi::metal
