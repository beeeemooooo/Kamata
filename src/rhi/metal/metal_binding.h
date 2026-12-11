// rhi/metal/metal_binding.h -- the Metal backend's binding model and compute pipelines (K13 phase 2, slice B1; docs/status/k13/phase1.md, "Phase 2" item 3).
// What the device owns for them, behind one class so that the part that needs Apple's Metal Shader Converter (libmetalirconverter) is in two files that are built only when
// the library is found (rhi/CMakeLists.txt); without it `make` returns null and the device refuses descriptor sets and pipelines with kUnsupportedAdapter.
//
// The model, in the terms of rhi/gpu.h:
//  - The descriptor heap is one MTLBuffer of IRDescriptorTableEntry, kHeapDescriptors (2^18, as Direct3D 12's ShaderHeap::kDescriptors) entries. A DescriptorSet is a run of
//    it, so baseIndex() is the same number on both backends and the shaders keep rhi_heap.hlsli.
//  - A pipeline is made from the DXIL of its ShaderRef at creation, with the root signature of its Layout (metal_root_signature.h); the converted library is cached by
//    (the DXIL's content, layout); the pipeline states are the callers'.
//  - Residency and order: a resource named by a descriptor is reached through the heap's buffer, which Metal follows neither for residency nor for ordering. Residency is the
//    device's one MTLResidencySet (metal_residency.h: every buffer and texture the device makes, the heap and the null entries); order is the queue-wide fence chain (metal_impl.h:
//    every encoder waits for the one before it). The binding model keeps no list of what the sets name, and an encoder declares nothing (slice B1 declared every live entry to every
//    encoder, and cost 0.26 / 2.5 / 34 ms a pass with 1000 / 4000 / 16000 live entries: debt D2046, closed by slice B3).
#pragma once

#import <Metal/Metal.h>

#include <memory>

#include "rhi/gpu.h"
#include "rhi/metal/metal_residency.h"

namespace kamata::rhi::metal {

constexpr uint32_t kHeapDescriptors = 1u << 18; // the same capacity as the Direct3D 12 shader heap, so an index means the same on both backends
constexpr uint32_t kArgumentBufferIndex = 2;    // kIRArgumentBufferBindPoint of the converter's runtime header (checked when the model is made)
constexpr uint32_t kVertexBufferIndex = 6;      // kIRVertexBufferBindPoint: vertex slot s is buffer 6 + s (checked when the model is made)
constexpr uint32_t kStageInAttributeStart = 11;  // kIRStageInAttributeStartIndex: the first stage-in attribute of a vertex shader (checked when the model is made)
constexpr uint32_t kMaxVertexSlots = 8;         // as the Direct3D 12 backend's setVertexBuffers

class RootSignature;

// A compute pipeline: the Metal state, the root signature of its layout (which says where the argument buffer's parts are) and the threadgroup size its shader declares.
class PipelineImpl final : public Pipeline
{
public:
    PipelineImpl(const Layout &l, id<MTLComputePipelineState> s, std::shared_ptr<const RootSignature> r, MTLSize tg) : state(s), root(std::move(r)), threadgroup(tg) { layout_ = l; }
    id<MTLComputePipelineState> state;
    std::shared_ptr<const RootSignature> root;
    MTLSize threadgroup;
};

// A graphics pipeline. Metal splits the RHI's one Pipeline in three: the render pipeline state (shaders, formats, blend, vertex layout), the depth-stencil state, and what the
// encoder keeps (cull, winding, depth clip, depth bias): `Fixed` is all of it, which the list copies and sets again on each new encoder.
class GraphicsPipelineImpl final : public Pipeline
{
public:
    struct Fixed
    {
        id<MTLRenderPipelineState> state = nil;
        id<MTLDepthStencilState> depthStencil = nil;
        MTLCullMode cull = MTLCullModeNone;
        MTLWinding winding = MTLWindingClockwise;
        MTLDepthClipMode clip = MTLDepthClipModeClip;
        float depthBias = 0.0f, slopeScale = 0.0f;
        uint32_t colorCount = 0;
        MTLPixelFormat colors[kMaxColorTargets] = {};
        MTLPixelFormat depth = MTLPixelFormatInvalid;
        bool stencil = false;            // the depth format has a stencil plane
        uint32_t slots = 0;              // the vertex slots the layout reads (bit s: slot s)
    };
    GraphicsPipelineImpl(const Layout &l, const Fixed &f, std::shared_ptr<const RootSignature> r) : fixed(f), root(std::move(r)) { layout_ = l; }
    Fixed fixed;
    std::shared_ptr<const RootSignature> root;
};

class BindingModel
{
public:
    // Null when this build has no Metal Shader Converter. Throws kUnsupportedAdapter when the GPU cannot make the heap or its sampler states.
    static std::shared_ptr<BindingModel> make(id<MTLDevice> device, uint32_t anisotropy, std::shared_ptr<Residency> residency);
    ~BindingModel();

    std::shared_ptr<DescriptorSet> createSet(uint32_t count, const char *name);
    // Thread-safe. Throws kLimitExceeded with the converter's message for DXIL it refuses.
    std::shared_ptr<Pipeline> computePipeline(const Layout &l, const ShaderRef &cs);
    // Thread-safe. Throws kLimitExceeded for what cannot be mapped (or that the converter or Metal refuses), with the reason.
    std::shared_ptr<Pipeline> graphicsPipeline(const GraphicsDesc &d);
    // The root signature of `l`, made once per distinct set of bindings. Thread-safe.
    std::shared_ptr<const RootSignature> rootSignature(const Layout &l);
    // The draws, through the converter's runtime helpers: they bind the draw-parameter buffers the converted vertex shaders read (SV_VertexID, SV_InstanceID, the base vertex and
    // instance). Triangle lists, 32-bit indices. The helpers are in the runtime header's implementation half, which one file of the program holds (metal_descriptors.mm).
    void draw(id<MTLRenderCommandEncoder> encoder, uint32_t vertexCount, uint32_t firstVertex, uint32_t instanceCount, uint32_t firstInstance);
    void drawIndexed(id<MTLRenderCommandEncoder> encoder, uint32_t indexCount, id<MTLBuffer> indices, uint64_t indexOffset, int32_t baseVertex, uint32_t instanceCount, uint32_t firstInstance);
    uint64_t heapAddress() const;
    uint32_t liveEntries() const; // the entries of the sets that are alive
    uint64_t samplerTableAddress() const;

    struct Impl;
    explicit BindingModel(std::shared_ptr<Impl> impl);

private:
    std::shared_ptr<Impl> impl_;
};

} // namespace kamata::rhi::metal
