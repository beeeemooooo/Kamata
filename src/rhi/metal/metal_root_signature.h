// rhi/metal/metal_root_signature.h -- a Layout as Metal Shader Converter's root signature, and the top-level argument buffer it lays out (K13 phase 2, slice B1).
// Portable C++ over the converter's C header: no Metal type, so the layout arithmetic is checked on its own.
//
// The root signature is built as the Direct3D 12 backend builds its own (d3d12_layout.cpp, serializeLayout): the layout's parameters in order (Constants: 32-bit
// constants at b<reg>; Buffer: a root SRV at t<reg>; RwBuffer: a root UAV at u<reg>; all in register space 0), then one descriptor table over the heap with one
// unbounded range per space of rhi/heap_spaces.h, then the six static samplers of rhi/layout.h. The converter turns that into a top-level argument buffer
// (kIRArgumentBufferBindPoint); where each parameter sits in it is read from the converter (IRRootSignatureGetResourceLocations), never assumed, and kept in `ArgumentLayout`.
//
// What the converter does (observed, Metal Shader Converter 4.0.3, on the layout b0 x 3 words, root SRV t0, root UAV u0): the parameters in the layout's order, each at the
// next offset its type allows (32-bit constants at 4-byte alignment, a 64-bit GPU address at 8), then the heap's table, then the static samplers' table:
//   offset  0: b0, 12 bytes of constants        offset 16: t0, the root SRV's GPU address      offset 24: u0, the root UAV's GPU address
//   offset 32: the GPU address of the heap (an IRDescriptorTableEntry array)   offset 40: the GPU address of the six static samplers (IRDescriptorTableEntry each)   size 48
// A pointer parameter is the buffer's GPU address plus the offset given to setBuffer; the heap and sampler tables are the device's and written once per layout.
#pragma once

#include <cstdint>
#include <memory>

#include "rhi/layout.h"

struct IRRootSignature;

namespace kamata::rhi::metal {

// The six static samplers as both builders (the converter's descriptors in metal_root_signature.cpp, Metal's sampler states in metal_descriptors.mm) read them: one table, in the
// order of StaticSampler, so the root signature and the sampler table the argument buffer points at cannot disagree.
enum class SamplerFilter : uint8_t
{
    Point,
    Linear,
    Anisotropic
};
enum class SamplerAddress : uint8_t
{
    Clamp,
    Wrap
};
struct StaticSamplerKind
{
    SamplerFilter filter;
    SamplerAddress address;
};
constexpr StaticSamplerKind kStaticSamplerKinds[kStaticSamplerCount] = {
    {SamplerFilter::Point, SamplerAddress::Clamp},       // SamplerPointClamp
    {SamplerFilter::Point, SamplerAddress::Wrap},        // SamplerPointWrap
    {SamplerFilter::Linear, SamplerAddress::Clamp},      // SamplerLinearClamp
    {SamplerFilter::Linear, SamplerAddress::Wrap},       // SamplerLinearWrap
    {SamplerFilter::Anisotropic, SamplerAddress::Clamp}, // SamplerAnisoClamp
    {SamplerFilter::Anisotropic, SamplerAddress::Wrap},  // SamplerAnisoWrap
};

// Where the parts of a layout sit in its top-level argument buffer: byte offsets from the start, and the size to allocate.
struct ArgumentLayout
{
    uint32_t paramOffset[kMaxParams] = {}; // of each parameter: its constants, or its 64-bit GPU address
    uint32_t heapTableOffset = 0;          // the 64-bit GPU address of the descriptor heap (the first IRDescriptorTableEntry)
    uint32_t samplerTableOffset = 0;       // the 64-bit GPU address of the table of the six static samplers (the converter makes them a table, which the device fills once)
    uint32_t bytes = 0;                    // the whole buffer, a multiple of 8
};

class RootSignature
{
public:
    // `anisotropy`: DeviceOptions::anisotropy (the two anisotropic samplers). Throws rhi::Error (kLimitExceeded) for a layout that is not valid() or that the converter refuses.
    RootSignature(const Layout &l, uint32_t anisotropy);
    ~RootSignature();
    RootSignature(const RootSignature &) = delete;
    RootSignature &operator=(const RootSignature &) = delete;

    const IRRootSignature *get() const { return root_; }
    const ArgumentLayout &arguments() const { return arguments_; }
    const Layout &layout() const { return layout_; }

private:
    Layout layout_;
    IRRootSignature *root_ = nullptr;
    ArgumentLayout arguments_;
};

} // namespace kamata::rhi::metal
