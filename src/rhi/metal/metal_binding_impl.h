// rhi/metal/metal_binding_impl.h -- what BindingModel holds (metal_binding.h). Private to metal_descriptors.mm and metal_pipeline.mm, the two files that need Metal Shader Converter.
#pragma once

#import <Metal/Metal.h>

#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "core/freelist.h"
#include "rhi/metal/metal_binding.h"
#include "rhi/metal/metal_impl.h"
#include "rhi/metal/metal_root_signature.h"

#include <metal_irconverter/metal_irconverter.h>
#include <metal_irconverter_runtime/metal_irconverter_runtime.h>

namespace kamata::rhi::metal {

// What a vertex shader reads: an input of its signature (the reflection's lowercase semantic and index, "position0") and the stage-in attribute number the converter gave it.
struct ShaderInput
{
    std::string name;
    uint32_t attribute = 0;
};

struct CompiledShader
{
    id<MTLLibrary> library = nil;
    std::string entry;
    MTLSize group = {0, 0, 0};       // a compute shader's threadgroup
    std::vector<ShaderInput> inputs; // a vertex shader's inputs
};

struct BindingModel::Impl
{
    Impl(id<MTLDevice> device, uint32_t anisotropy, std::shared_ptr<Residency> residency);
    ~Impl();

    id<MTLDevice> device;
    uint32_t anisotropy;
    std::shared_ptr<Residency> residency; // the heap, the sampler table and the null entries are members

    // The descriptor heap: shared memory the CPU fills and the GPU reads.
    id<MTLBuffer> heap = nil;
    IRDescriptorTableEntry *entries = nullptr;
    std::mutex heapLock;
    core::FreeList freeRuns{kHeapDescriptors};
    uint32_t liveEntries = 0;                   // guarded by heapLock
    uint32_t allocate(uint32_t count);          // the first entry of a free run; throws when there is none
    void release(uint32_t base, uint32_t count);

    // The six static samplers as a table the argument buffer points at (the converter makes static samplers a descriptor table).
    id<MTLBuffer> samplerTable = nil;
    NSArray<id<MTLSamplerState>> *samplers = nil;

    // What a null entry reads: a 1x1 texture and a buffer of zeros, and (index 1) a pair a null writable entry may scribble on.
    id<MTLTexture> nullTexture[2] = {nil, nil};
    id<MTLBuffer> nullBuffer[2] = {nil, nil};

    std::mutex cacheLock;
    std::map<std::string, std::shared_ptr<RootSignature>> roots;
    // What a pipeline needs of a converted shader, kept by content (metal_pipeline.mm cacheKey): the library and the threadgroup size its reflection gave. The pipeline states are
    // not kept: they belong to whoever asked for them.
    std::map<std::string, CompiledShader> shaders;
    // The depth-stencil states, by the fields of the description that change them (metal_pipeline.mm depthStencilState): a handful serve every pipeline.
    std::map<std::string, id<MTLDepthStencilState>> depthStencils;
};

} // namespace kamata::rhi::metal
