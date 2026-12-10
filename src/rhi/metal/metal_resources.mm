// rhi/metal/metal_resources.mm -- buffers and textures (K13 phase 2). Written fresh for Kamata; the Direct3D 12 backend (d3d12_buffer.cpp, d3d12_texture.cpp)
// is the reference for what each call means.
//
// Memory: Gpu is MTLStorageModePrivate; Upload and Readback are Shared and mapped for life. Every texture is Private (depth formats cannot be
// anything else on every Mac), so a CPU read of a texture goes through a Readback buffer, as on Direct3D 12. Resources keep Metal's default hazard
// tracking, and the device's fence chain orders every encoder (metal_impl.h), so use() has nothing to record. Each is a member of the device's residency set from its creation to
// its destruction (metal_residency.h).
#import <Metal/Metal.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "rhi/metal/metal_impl.h"

namespace kamata::rhi::metal {

namespace {

NSString *labelOf(const char *name) { return name ? [NSString stringWithUTF8String:name] : nil; }

} // namespace

std::shared_ptr<Buffer> DeviceImpl::createBuffer(const BufferDesc &d, const void *init, uint64_t initBytes)
{
    @autoreleasepool {
        const char *what = d.name ? d.name : "a buffer";
        if (init && initBytes && d.mem == Memory::Gpu) // a Gpu buffer has no CPU address; its bytes come from an Upload buffer and a copy
        {
            char message[200];
            std::snprintf(message, sizeof message, "createBuffer '%s': init needs Upload memory (a Gpu buffer is filled by a copy)", what);
            fail(kLimitExceeded, message, __FILE__, __LINE__);
        }
        if (d.bytes == 0 || d.bytes > device_.maxBufferLength)
            failAllocation(d.bytes == 0 ? kLimitExceeded : kOutOfMemory, what, d.bytes, __FILE__, __LINE__);
        const MTLResourceOptions options = d.mem == Memory::Gpu ? MTLResourceStorageModePrivate : MTLResourceStorageModeShared;
        id<MTLBuffer> b = [device_ newBufferWithLength:size_t(d.bytes) options:options];
        if (b == nil)
            failAllocation(kOutOfMemory, what, d.bytes, __FILE__, __LINE__);
        b.label = labelOf(d.name);
        auto buffer = std::make_shared<BufferImpl>(d, b, residency_);
        const uint64_t n = std::min(initBytes, d.bytes);
        if (init && n)
            std::memcpy(buffer->mapped(), init, size_t(n));
        return buffer;
    }
}

MTLTextureDescriptor *DeviceImpl::textureDescriptor(const TextureDesc &d) const
{
    const char *what = d.name ? d.name : "?";
    char message[200];
    if (d.fmt == Format::D32S8 && d.mips > 1) // its planes move together (the Direct3D 12 backend refuses it for its state tracker)
    {
        std::snprintf(message, sizeof message, "createTexture '%s': a D32S8 texture has one mip, %u asked", what, d.mips);
        fail(kLimitExceeded, message, __FILE__, __LINE__);
    }
    const uint32_t mips = std::max(d.mips, 1u);
    uint32_t most = 1;
    for (uint32_t s = std::max(d.w, d.h); s > 1; s >>= 1)
        ++most;
    if (d.w == 0 || d.h == 0 || mips > most || pixelFormat(d.fmt) == MTLPixelFormatInvalid)
    {
        std::snprintf(message, sizeof message, "createTexture '%s': %ux%u with %u mips of format %d is not a texture", what, d.w, d.h, mips, int(d.fmt));
        fail(kLimitExceeded, message, __FILE__, __LINE__);
    }
    if (!formatSupports(device_, d.fmt, FormatSample))
    {
        std::snprintf(message, sizeof message, "createTexture '%s': this GPU does not support format %d", what, int(d.fmt));
        fail(kLimitExceeded, message, __FILE__, __LINE__);
    }
    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pixelFormat(d.fmt) width:d.w height:d.h mipmapped:NO];
    td.mipmapLevelCount = mips;
    td.storageMode = MTLStorageModePrivate;
    MTLTextureUsage usage = MTLTextureUsageShaderRead;
    if (d.usage & UseShaderWrite)
        usage |= MTLTextureUsageShaderWrite;
    if (d.usage & (UseRenderTarget | UseDepthStencil))
        usage |= MTLTextureUsageRenderTarget;
    td.usage = usage;
    return td;
}

uint64_t DeviceImpl::textureBytes(const TextureDesc &d) const
{
    @autoreleasepool {
        const MTLSizeAndAlign sa = [device_ heapTextureSizeAndAlignWithDescriptor:textureDescriptor(d)];
        return (uint64_t(sa.size) + sa.align - 1) / sa.align * sa.align;
    }
}

std::shared_ptr<Texture> DeviceImpl::createTexture(const TextureDesc &d)
{
    @autoreleasepool {
        MTLTextureDescriptor *td = textureDescriptor(d);
        const uint64_t bytes = textureBytes(d);
        id<MTLTexture> t = [device_ newTextureWithDescriptor:td];
        if (t == nil)
            failAllocation(kOutOfMemory, d.name ? d.name : "a texture", bytes, __FILE__, __LINE__);
        t.label = labelOf(d.name);
        return std::make_shared<TextureImpl>(d, t, bytes, residency_);
    }
}

} // namespace kamata::rhi::metal
