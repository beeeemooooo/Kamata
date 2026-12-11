// rhi/metal/metal_commands.mm -- the command list (K13 phase 2, slices A and B1): copies, clears, timestamps, scopes and the compute binding (metal_compute.mm). Written fresh
// for Kamata; the Direct3D 12 backend (d3d12_commands.cpp) is the reference for what each call means.
//
// A list is one MTLCommandBuffer with at most one open encoder: consecutive copies share a blit encoder, consecutive dispatches a compute encoder, a pass is a render encoder
// (metal_graphics.mm), a clear is a render pass of its own with a clear load action, a timestamp is a one-line copy pass stamped at its start. Every encoder joins the device's
// fence chain (metal_impl.h, "Order"), which orders them whatever they name, so use() records nothing between encoders. Indirect execution refuses with
// kUnsupportedAdapter (the slice after B2); acceleration structures refuse for good (the Mac has no ray tracing).
#import <Metal/Metal.h>

#include <algorithm>
#include <cstdio>

#include "rhi/metal/metal_impl.h"
#include "rhi/metal/metal_layout.h"

namespace kamata::rhi::metal {

namespace {

BufferImpl *bufferOf(Buffer *b) { return static_cast<BufferImpl *>(b); }
TextureImpl *textureOf(Texture *t) { return static_cast<TextureImpl *>(t); }

uint32_t mipExtent(uint32_t size, uint32_t mip) { return std::max(size >> mip, 1u); }
uint32_t alignUp(uint32_t v, uint32_t a) { return (v + a - 1) / a * a; }

// The size of a copy between a buffer and mip `mip` at (x, y), checked and never clamped: the footprint (0: the rest of the mip) may be rounded up to
// the block of a block format (a 2x2 tail mip of BC7 is a 4x4 footprint) and no more. The origin of a block format is a multiple of the block. Anything else
// is a misuse. Returns the size Metal is asked for, which stops at the mip's edge (what Metal allows of a block format there).
MTLSize copySize(const char *call, const FormatInfo &fi, const SubresourceLayout &at, uint32_t mw, uint32_t mh, uint32_t x, uint32_t y)
{
    if (x % fi.blockW != 0 || y % fi.blockH != 0)
        misuse(call, "the origin of a block format is not a multiple of the block");
    if (x >= mw || y >= mh)
        misuse(call, "the origin is outside the mip");
    const uint32_t w = at.width ? at.width : mw - x, h = at.height ? at.height : mh - y;
    if (w == 0 || h == 0 || w > alignUp(mw - x, fi.blockW) || h > alignUp(mh - y, fi.blockH))
        misuse(call, "the footprint is larger than the mip (only the block's rounding is allowed)");
    if (at.rowPitch % kRowPitchAlignment != 0 || at.rowPitch < uint64_t(alignUp(w, fi.blockW) / fi.blockW) * fi.blockBytes ||
        at.rows < alignUp(h, fi.blockH) / fi.blockH)
        misuse(call, "the footprint's pitch or rows do not hold its size");
    return MTLSizeMake(std::min(w, mw - x), std::min(h, mh - y), 1);
}

} // namespace

void CommandListImpl::open(id<MTLCommandBuffer> cb)
{
    cb_ = cb;
    blit_ = nil;
    compute_ = nil;
    render_ = nil;
    scopeDepth_ = scopeCount_ = 0;
    if (scopes_ && scopes_->stamps)
        scopes_->stamps->busy = false; // a list that was never submitted (a misuse) gives its stamps back
    scopes_.reset();
    openScopeRecords_.clear();
    for (Binding &b : bindings_)
        b.clear();
    active_ = nullptr;
    pipeline_ = encoderPipeline_ = nil;
    gfx_ = GraphicsPipelineImpl::Fixed{};
    gfxSet_ = false;
    for (VertexSlot &v : vertex_)
        v = VertexSlot{};
    index_ = nil;
    viewportSet_ = scissorSet_ = blendSet_ = false;
    stencilRef_ = 0;
    pass_ = PassDesc{};
    passOpen_ = passResumed_ = formatsChecked_ = scissorEmpty_ = false;
    ringOffset_ = 0; // Device::begin() hands the list out once the GPU is past its last submission: the ring (kept, at the size it grew to) is free again
}

id<MTLCommandBuffer> CommandListImpl::close()
{
    endEncoder();
    id<MTLCommandBuffer> cb = cb_;
    cb_ = nil;
    return cb;
}

id<MTLBlitCommandEncoder> CommandListImpl::blit()
{
    if (blit_ == nil)
    {
        endEncoder();
        blit_ = [cb_ blitCommandEncoder];
        device_.noteEncoder();
        chainWait(device_.chain(), blit_);
    }
    return blit_;
}

void CommandListImpl::endOnChain(id<MTLRenderCommandEncoder> e)
{
    device_.noteEncoder();
    chainWait(device_.chain(), e, MTLRenderStageVertex | MTLRenderStageFragment); // a clear-only encoder has no vertex work to hold the wait
    chainSignal(device_.chain(), e);
    [e endEncoding];
}

void CommandListImpl::endEncoder()
{
    if (blit_ != nil)
    {
        chainSignal(device_.chain(), blit_);
        [blit_ endEncoding];
        blit_ = nil;
    }
    if (compute_ != nil)
    {
        chainSignal(device_.chain(), compute_);
        [compute_ endEncoding];
        compute_ = nil;
        encoderPipeline_ = nil;
    }
    if (render_ != nil)
    {
        chainSignal(device_.chain(), render_);
        [render_ endEncoding];
        render_ = nil;
    }
}

// ---- what is not in this slice (the compute binding is in metal_compute.mm, passes and draws in metal_graphics.mm) -------------------------------------------------------

void CommandListImpl::buildAccel(AccelStruct *, bool) { noRayTracing("buildAccel"); }
void CommandListImpl::accelBarrier(AccelStruct *) { noRayTracing("accelBarrier"); }
void CommandListImpl::queryCompactedSize(AccelStruct *) { noRayTracing("queryCompactedSize"); }
void CommandListImpl::compactAccel(AccelStruct *, AccelStruct *) { noRayTracing("compactAccel"); }
void CommandListImpl::executeIndirect(IndirectSignature *, uint32_t, Buffer *, uint64_t) { unsupported("executeIndirect"); }

// ---- clears ------------------------------------------------------------------------------------------------------------------------------

void CommandListImpl::clearColor(Texture *t, const float rgba[4])
{
    @autoreleasepool {
        if (!(t->desc().usage & UseRenderTarget) || formatInfo(t->desc().fmt).depth)
            misuse("clearColor", "the texture is not a render target");
        endEncoder();
        MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
        MTLRenderPassColorAttachmentDescriptor *c = pass.colorAttachments[0];
        c.texture = textureOf(t)->texture;
        c.loadAction = MTLLoadActionClear;
        c.storeAction = MTLStoreActionStore;
        c.clearColor = MTLClearColorMake(rgba[0], rgba[1], rgba[2], rgba[3]);
        endOnChain([cb_ renderCommandEncoderWithDescriptor:pass]);
    }
}

void CommandListImpl::clearDepthStencil(Texture *t, float depth, uint8_t stencil)
{
    @autoreleasepool {
        if (!(t->desc().usage & UseDepthStencil) || !formatInfo(t->desc().fmt).depth)
            misuse("clearDepthStencil", "the texture is not a depth-stencil target");
        endEncoder();
        MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
        id<MTLTexture> texture = textureOf(t)->texture;
        pass.depthAttachment.texture = texture;
        pass.depthAttachment.loadAction = MTLLoadActionClear;
        pass.depthAttachment.storeAction = MTLStoreActionStore;
        pass.depthAttachment.clearDepth = depth;
        if (t->desc().fmt == Format::D32S8)
        {
            pass.stencilAttachment.texture = texture;
            pass.stencilAttachment.loadAction = MTLLoadActionClear;
            pass.stencilAttachment.storeAction = MTLStoreActionStore;
            pass.stencilAttachment.clearStencil = stencil;
        }
        endOnChain([cb_ renderCommandEncoderWithDescriptor:pass]);
    }
}

// ---- copies ------------------------------------------------------------------------------------------------------------------------------

void CommandListImpl::copyBuffer(Buffer *dst, uint64_t dstOffset, Buffer *src, uint64_t srcOffset, uint64_t bytes)
{
    if (srcOffset + bytes > src->bytes() || dstOffset + bytes > dst->bytes())
        misuse("copyBuffer", "the range is past a buffer");
    if (bytes == 0)
        return;
    @autoreleasepool {
        [blit() copyFromBuffer:bufferOf(src)->buffer sourceOffset:size_t(srcOffset) toBuffer:bufferOf(dst)->buffer destinationOffset:size_t(dstOffset) size:size_t(bytes)];
    }
}

void CommandListImpl::copyBufferToTexture(Texture *dst, uint32_t mip, Buffer *src, const SubresourceLayout &at, uint32_t dstX, uint32_t dstY)
{
    const TextureDesc &td = dst->desc();
    if (mip >= std::max(td.mips, 1u) || formatInfo(td.fmt).depth)
        misuse("copyBufferToTexture", "no such mip, or a depth texture");
    if (at.offset + at.bytes > src->bytes())
        misuse("copyBufferToTexture", "the footprint is past the buffer");
    const MTLSize size = copySize("copyBufferToTexture", formatInfo(td.fmt), at, mipExtent(td.w, mip), mipExtent(td.h, mip), dstX, dstY);
    @autoreleasepool {
        [blit() copyFromBuffer:bufferOf(src)->buffer
                  sourceOffset:size_t(at.offset)
             sourceBytesPerRow:at.rowPitch
           sourceBytesPerImage:size_t(at.rowPitch) * at.rows
                    sourceSize:size
                     toTexture:textureOf(dst)->texture
              destinationSlice:0
              destinationLevel:mip
             destinationOrigin:MTLOriginMake(dstX, dstY, 0)];
    }
}

void CommandListImpl::copyTextureToBuffer(Buffer *dst, const SubresourceLayout &at, Texture *src, uint32_t mip)
{
    const TextureDesc &td = src->desc();
    if (mip >= std::max(td.mips, 1u) || formatInfo(td.fmt).depth)
        misuse("copyTextureToBuffer", "no such mip, or a depth texture");
    if (at.offset + at.bytes > dst->bytes())
        misuse("copyTextureToBuffer", "the footprint is past the buffer");
    const MTLSize size = copySize("copyTextureToBuffer", formatInfo(td.fmt), at, mipExtent(td.w, mip), mipExtent(td.h, mip), 0, 0);
    @autoreleasepool {
        [blit() copyFromTexture:textureOf(src)->texture
                    sourceSlice:0
                    sourceLevel:mip
                   sourceOrigin:MTLOriginMake(0, 0, 0)
                     sourceSize:size
                       toBuffer:bufferOf(dst)->buffer
              destinationOffset:size_t(at.offset)
         destinationBytesPerRow:at.rowPitch
       destinationBytesPerImage:size_t(at.rowPitch) * at.rows];
    }
}

void CommandListImpl::copyTexture(Texture *dst, uint32_t dstX, uint32_t dstY, Texture *src, const Rect *srcBox)
{
    const TextureDesc &sd = src->desc(), &dd = dst->desc();
    if (sd.fmt != dd.fmt)
        misuse("copyTexture", "the formats differ");
    const Rect box = srcBox ? *srcBox : Rect{0, 0, int32_t(sd.w), int32_t(sd.h)};
    if (box.left < 0 || box.top < 0 || box.right <= box.left || box.bottom <= box.top || uint32_t(box.right) > sd.w || uint32_t(box.bottom) > sd.h)
        misuse("copyTexture", "the source box is outside the texture");
    const uint32_t w = uint32_t(box.right - box.left), h = uint32_t(box.bottom - box.top);
    if (dstX + w > dd.w || dstY + h > dd.h)
        misuse("copyTexture", "the destination is past the texture");
    const FormatInfo fi = formatInfo(sd.fmt);
    if (box.left % fi.blockW || box.top % fi.blockH || dstX % fi.blockW || dstY % fi.blockH)
        misuse("copyTexture", "the origin of a block format is not a multiple of the block");
    @autoreleasepool {
        [blit() copyFromTexture:textureOf(src)->texture
                    sourceSlice:0
                    sourceLevel:0
                   sourceOrigin:MTLOriginMake(uint32_t(box.left), uint32_t(box.top), 0)
                     sourceSize:MTLSizeMake(w, h, 1)
                      toTexture:textureOf(dst)->texture
               destinationSlice:0
               destinationLevel:0
              destinationOrigin:MTLOriginMake(dstX, dstY, 0)];
    }
}

// ---- timing and scopes ---------------------------------------------------------------------------------------------------------------------

void CommandListImpl::timestamp(TimestampSet *s, uint32_t index)
{
    TimestampsImpl *t = static_cast<TimestampsImpl *>(s);
    if (index >= t->count())
        misuse("timestamp", "the index is past the set");
    @autoreleasepool {
        endEncoder();
        // The start of a pass is stamped; the pass writes one word of scratch so that the driver does not drop it as empty.
        MTLBlitPassDescriptor *pass = [MTLBlitPassDescriptor blitPassDescriptor];
        pass.sampleBufferAttachments[0].sampleBuffer = t->samples;
        pass.sampleBufferAttachments[0].startOfEncoderSampleIndex = index;
        pass.sampleBufferAttachments[0].endOfEncoderSampleIndex = MTLCounterDontSample;
        id<MTLBlitCommandEncoder> e = [cb_ blitCommandEncoderWithDescriptor:pass];
        device_.noteEncoder();
        chainWait(device_.chain(), e);
        [e fillBuffer:device_.scratch() range:NSMakeRange(0, 4) value:0];
        chainSignal(device_.chain(), e);
        [e endEncoding];
    }
}

void CommandListImpl::resolveTimestamps(TimestampSet *s, uint32_t first, uint32_t count)
{
    TimestampsImpl *t = static_cast<TimestampsImpl *>(s);
    if (uint64_t(first) + count > t->count())
        misuse("resolveTimestamps", "the range is past the set");
    (void)count; // Metal resolves on the CPU in Device::readTimestamps, once the GPU is done (metal_timestamps.mm says why)
}

} // namespace kamata::rhi::metal
