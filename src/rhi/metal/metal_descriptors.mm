// rhi/metal/metal_descriptors.mm -- the descriptor heap and descriptor sets (K13 phase 2, slices B1 and B3; the design is in metal_binding.h, residency in metal_residency.h).
// Written fresh for Kamata; the Direct3D 12 backend (d3d12_descriptor_set.cpp, d3d12_shader_heap.cpp) is the reference for what each call means.
//
// This file holds the converter's runtime header with its implementation (IR_PRIVATE_IMPLEMENTATION, once in the program): the helpers that encode a texture, a buffer or a
// sampler into an IRDescriptorTableEntry are inline functions of it.
#import <Metal/Metal.h>

#define IR_PRIVATE_IMPLEMENTATION
#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstring>

#include "rhi/metal/metal_binding_impl.h"

namespace kamata::rhi::metal {

namespace {

constexpr uint32_t kNullBufferBytes = 4096;

MTLSamplerDescriptor *samplerDescriptor(uint32_t k, uint32_t anisotropy)
{
    // From kStaticSamplerKinds, the table the root signature's static samplers are built from too.
    MTLSamplerDescriptor *d = [[MTLSamplerDescriptor alloc] init];
    const StaticSamplerKind &kind = kStaticSamplerKinds[k];
    const MTLSamplerMinMagFilter mm = kind.filter == SamplerFilter::Point ? MTLSamplerMinMagFilterNearest : MTLSamplerMinMagFilterLinear;
    d.minFilter = d.magFilter = mm;
    d.mipFilter = kind.filter == SamplerFilter::Point ? MTLSamplerMipFilterNearest : MTLSamplerMipFilterLinear;
    d.maxAnisotropy = kind.filter == SamplerFilter::Anisotropic ? std::max(anisotropy, 1u) : 1;
    d.sAddressMode = d.tAddressMode = d.rAddressMode = kind.address == SamplerAddress::Clamp ? MTLSamplerAddressModeClampToEdge : MTLSamplerAddressModeRepeat;
    d.borderColor = MTLSamplerBorderColorTransparentBlack;
    d.lodMinClamp = 0.0f;
    d.lodMaxClamp = FLT_MAX;
    d.compareFunction = MTLCompareFunctionNever;
    d.supportArgumentBuffers = YES; // an argument buffer may reference a sampler only when it was made for it
    return d;
}

id<MTLTexture> zeroTexture(id<MTLDevice> device, const char *label)
{
    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float width:1 height:1 mipmapped:NO];
    td.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
    td.storageMode = MTLStorageModeShared;
    id<MTLTexture> t = [device newTextureWithDescriptor:td];
    if (t == nil)
        fail(kUnsupportedAdapter, "the Metal device refused the texture a null descriptor reads", __FILE__, __LINE__);
    const float zeros[4] = {0, 0, 0, 0};
    [t replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:zeros bytesPerRow:sizeof zeros];
    t.label = [NSString stringWithUTF8String:label];
    return t;
}

} // namespace

BindingModel::Impl::Impl(id<MTLDevice> d, uint32_t aniso, std::shared_ptr<Residency> r) : device(d), anisotropy(aniso), residency(std::move(r))
{
    if (kIRArgumentBufferBindPoint != kArgumentBufferIndex || kIRVertexBufferBindPoint != kVertexBufferIndex || kIRStageInAttributeStartIndex != kStageInAttributeStart)
        fail(kUnsupportedAdapter, "the converter's argument buffer or vertex buffer bind point is not the one this backend was written for", __FILE__, __LINE__);
    heap = [device newBufferWithLength:size_t(kHeapDescriptors) * sizeof(IRDescriptorTableEntry) options:MTLResourceStorageModeShared];
    samplerTable = [device newBufferWithLength:kStaticSamplerCount * sizeof(IRDescriptorTableEntry) options:MTLResourceStorageModeShared];
    if (heap == nil || samplerTable == nil)
        fail(kUnsupportedAdapter, "the Metal device refused the descriptor heap", __FILE__, __LINE__);
    heap.label = @"Kamata descriptor heap";
    samplerTable.label = @"Kamata static samplers";
    entries = static_cast<IRDescriptorTableEntry *>(heap.contents);
    std::memset(entries, 0, size_t(kHeapDescriptors) * sizeof(IRDescriptorTableEntry));

    NSMutableArray<id<MTLSamplerState>> *states = [NSMutableArray array];
    IRDescriptorTableEntry *table = static_cast<IRDescriptorTableEntry *>(samplerTable.contents);
    for (uint32_t k = 0; k < kStaticSamplerCount; ++k)
    {
        id<MTLSamplerState> s = [device newSamplerStateWithDescriptor:samplerDescriptor(k, anisotropy)];
        if (s == nil)
            fail(kUnsupportedAdapter, "the Metal device refused a static sampler", __FILE__, __LINE__);
        IRDescriptorTableSetSampler(&table[k], s, 0.0f);
        [states addObject:s];
    }
    samplers = states;
    for (int w = 0; w < 2; ++w)
    {
        nullTexture[w] = zeroTexture(device, w ? "Kamata null texture (written)" : "Kamata null texture");
        nullBuffer[w] = [device newBufferWithLength:kNullBufferBytes options:MTLResourceStorageModeShared]; // zero-filled
        if (nullBuffer[w] == nil)
            fail(kUnsupportedAdapter, "the Metal device refused the buffer a null descriptor reads", __FILE__, __LINE__);
        std::memset(nullBuffer[w].contents, 0, kNullBufferBytes);
    }
    // The null entries are members of the residency set below, like everything else a shader may reach. A null writable buffer entry is a view of 0 bytes (setBuffer), so the
    // bounds check drops every write to it and it is never touched; the null writable texture does take a shader's writes (Metal has no bounds check on a texture write to a
    // 1 x 1 texture) and nothing reads what lands in it but another null writable entry.
    for (id<MTLAllocation> a : {(id<MTLAllocation>)heap, (id<MTLAllocation>)samplerTable, (id<MTLAllocation>)nullTexture[0], (id<MTLAllocation>)nullTexture[1], (id<MTLAllocation>)nullBuffer[0], (id<MTLAllocation>)nullBuffer[1]})
        residency->add(a);
}

BindingModel::Impl::~Impl()
{
    for (id<MTLAllocation> a : {(id<MTLAllocation>)heap, (id<MTLAllocation>)samplerTable, (id<MTLAllocation>)nullTexture[0], (id<MTLAllocation>)nullTexture[1], (id<MTLAllocation>)nullBuffer[0], (id<MTLAllocation>)nullBuffer[1]})
        residency->remove(a);
}

uint32_t BindingModel::Impl::allocate(uint32_t count)
{
    std::lock_guard<std::mutex> lock(heapLock);
    uint32_t at = 0;
    if (!freeRuns.alloc(count, at))
    {
        char message[120];
        std::snprintf(message, sizeof message, "createDescriptorSet: no run of %u entries is free in the %u-entry heap", count, kHeapDescriptors);
        fail(kLimitExceeded, message, __FILE__, __LINE__);
    }
    liveEntries += count;
    return at;
}

void BindingModel::Impl::release(uint32_t base, uint32_t count)
{
    std::lock_guard<std::mutex> lock(heapLock);
    freeRuns.release(base, count);
    liveEntries -= count;
}

// ---- descriptor sets -------------------------------------------------------------------------------------------------------------------

namespace {

class DescriptorSetImpl final : public DescriptorSet
{
public:
    DescriptorSetImpl(std::shared_ptr<BindingModel::Impl> model, uint32_t base, uint32_t count) : model_(std::move(model)), base_(base), slots_(count) { count_ = count; }
    ~DescriptorSetImpl() override
    {
        model_->release(base_, count_);
    }

    void set(uint32_t index, Texture *t, const View &v, bool writable) override
    {
        @autoreleasepool {
            check(index, "set");
            id<MTLTexture> view = model_->nullTexture[writable ? 1 : 0], base = view;
            if (t)
            {
                const TextureDesc &td = t->desc();
                if (writable && !(td.usage & UseShaderWrite))
                    misuse("DescriptorSet::set", "a writable entry needs a texture made with UseShaderWrite");
                if (v.mip >= int(std::max(td.mips, 1u)))
                    misuse("DescriptorSet::set", "the view's mip is past the texture's");
                base = view = static_cast<TextureImpl *>(t)->texture;
                if (v.mip >= 0 && std::max(td.mips, 1u) > 1)
                    view = [base newTextureViewWithPixelFormat:base.pixelFormat textureType:MTLTextureType2D levels:NSMakeRange(size_t(v.mip), 1) slices:NSMakeRange(0, 1)];
            }
            IRDescriptorTableSetTexture(&model_->entries[base_ + index], view, 0.0f, 0);
            replace(index, base, view);
        }
    }

    void setBuffer(uint32_t index, Buffer *b, uint32_t elements, uint32_t stride, bool writable) override
    {
        @autoreleasepool {
            check(index, "setBuffer");
            const uint64_t bytes = uint64_t(elements) * (stride ? stride : 4u);
            id<MTLBuffer> buffer = model_->nullBuffer[writable ? 1 : 0];
            if (b)
            {
                if (bytes > b->bytes())
                    misuse("DescriptorSet::setBuffer", "the view is larger than the buffer");
                if (writable && !(b->desc().usage & UseShaderWrite))
                    misuse("DescriptorSet::setBuffer", "a writable entry needs a buffer made with UseShaderWrite");
                buffer = static_cast<BufferImpl *>(b)->buffer;
            }
            IRBufferView view{};
            view.buffer = buffer;
            // A null writable entry is a view of 0 bytes: the bounds check (every pipeline has it) drops each write and reads 0, so nothing ever lands in the null buffer.
            view.bufferSize = (!b && writable) ? 0 : std::min<uint64_t>(bytes, buffer.length);
            IRDescriptorTableSetBufferView(&model_->entries[base_ + index], &view);
            replace(index, buffer, nil);
        }
    }

    // Ray tracing is not on the Mac at all (owner's decision, 2026-12-07; docs/status/k13/phase1.md): no acceleration structure exists to name.
    void setAccel(uint32_t, AccelStruct *) override { noRayTracing("DescriptorSet::setAccel"); }
    uint32_t baseIndex() const override { return base_; }

private:
    // What an entry names: the resource (a texture view's base) and the view the entry's handle came from, both kept alive with the entry (the heap's buffer retains nothing).
    // `named` is in the residency set while the resource exists (it is the device's own: metal_residency.h); a view is not a member itself, it is covered through its base texture.
    struct Slot
    {
        id<MTLResource> named = nil;
        id<MTLTexture> view = nil;
    };

    void check(uint32_t index, const char *call) const
    {
        if (index >= count_)
        {
            char message[120];
            std::snprintf(message, sizeof message, "DescriptorSet::%s: index %u is past the %u entries of the set", call, index, count_);
            fail(kLimitExceeded, message, __FILE__, __LINE__);
        }
    }
    void replace(uint32_t index, id<MTLResource> named, id<MTLTexture> view)
    {
        slots_[index] = Slot{named, view};
    }

    std::shared_ptr<BindingModel::Impl> model_;
    uint32_t base_;
    std::vector<Slot> slots_;
};

} // namespace

// ---- BindingModel ----------------------------------------------------------------------------------------------------------------------

std::shared_ptr<BindingModel> BindingModel::make(id<MTLDevice> device, uint32_t anisotropy, std::shared_ptr<Residency> residency)
{
    @autoreleasepool {
        return std::make_shared<BindingModel>(std::make_shared<Impl>(device, anisotropy, std::move(residency)));
    }
}

BindingModel::BindingModel(std::shared_ptr<Impl> impl) : impl_(std::move(impl)) {}
BindingModel::~BindingModel() = default;

std::shared_ptr<DescriptorSet> BindingModel::createSet(uint32_t count, const char *)
{
    if (count == 0)
        misuse("createDescriptorSet", "a set has at least one entry");
    return std::make_shared<DescriptorSetImpl>(impl_, impl_->allocate(count), count);
}

uint64_t BindingModel::heapAddress() const { return impl_->heap.gpuAddress; }

uint32_t BindingModel::liveEntries() const
{
    std::lock_guard<std::mutex> lock(impl_->heapLock);
    return impl_->liveEntries;
}
uint64_t BindingModel::samplerTableAddress() const { return impl_->samplerTable.gpuAddress; }

void BindingModel::draw(id<MTLRenderCommandEncoder> encoder, uint32_t vertexCount, uint32_t firstVertex, uint32_t instanceCount, uint32_t firstInstance)
{
    IRRuntimeDrawPrimitives(encoder, MTLPrimitiveTypeTriangle, firstVertex, vertexCount, instanceCount, firstInstance);
}

void BindingModel::drawIndexed(id<MTLRenderCommandEncoder> encoder, uint32_t indexCount, id<MTLBuffer> indices, uint64_t indexOffset, int32_t baseVertex, uint32_t instanceCount,
                               uint32_t firstInstance)
{
    IRRuntimeDrawIndexedPrimitives(encoder, MTLPrimitiveTypeTriangle, indexCount, MTLIndexTypeUInt32, indices, indexOffset, instanceCount, baseVertex, firstInstance);
}

} // namespace kamata::rhi::metal
