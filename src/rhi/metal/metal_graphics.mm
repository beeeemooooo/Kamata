// rhi/metal/metal_graphics.mm -- the command list's render half: beginPass and endPass, the state a draw reads, and the draws (K13 phase 2, slice B2). Written fresh for Kamata; the
// Direct3D 12 backend (d3d12_commands.cpp) is the reference for what each call means. The binder (root constants, root buffers, the argument ring) is metal_compute.mm's.
//
// Passes. On Direct3D 12 a pass is OMSetRenderTargets and the state is the command list's; on Metal a pass is a render encoder, and all the state the RHI calls the list's (the
// pipeline, the depth-stencil state, cull, winding, depth clip, depth bias, stencil reference, blend colour, viewport, scissor, vertex and index buffers, the argument buffer) is the
// encoder's and lost with it. So the list keeps all of it (`gfx_`, `vertex_`, `index_`, `viewport_`, ... in metal_impl.h) and the encoder is set from it: lazily, by dirty flags, before
// the next draw. beginPass opens the encoder at once (a Clear load happens without a draw), endPass closes it, and the state stays for the next beginPass, as gpu.h says.
//
// A pass that something interrupts. A copy, a dispatch, a clear, a timestamp or a scope ends the open encoder (a debug group and a blit live between encoders); the pass is still
// open in the RHI's terms (D3D12 has no such boundary), so the next draw opens an encoder again over the same attachments with every load action Load, and sets all the state again.
//
// Depth bias. D3D12 (D32F target, no bias clamp): bias = DepthBias * 2^(exponent(max z of the primitive) - 23) + SlopeScaledDepthBias * maxSlope. Metal: bias = depthBias * r +
// slopeScale * m, r "the smallest value that is guaranteed to produce a resolvable difference in the depth buffer": for a float32 depth buffer that is the same 2^(exponent - 23).
// So the RHI's two numbers go across unchanged (setDepthBias:slopeScale:clamp: with clamp 0, no clamp). rhi_metal_graphics_gpu measures how closely this matches (the `bias` case);
// the measured numbers are in docs/status/k13/phase1.md.
#import <Metal/Metal.h>

#include <algorithm>
#include <cstring>

#include "rhi/metal/metal_impl.h"

namespace kamata::rhi::metal {

namespace {

TextureImpl *textureOf(Texture *t) { return static_cast<TextureImpl *>(t); }

} // namespace

// ---- passes ----------------------------------------------------------------------------------------------------------------------------

void CommandListImpl::beginPass(const PassDesc &p)
{
    uint32_t colors = 0, w = 0, h = 0;
    auto size = [&](Texture *t) {
        if (w == 0)
            w = t->width(), h = t->height();
        else if (w != t->width() || h != t->height())
            misuse("beginPass", "the attachments differ in size");
    };
    while (colors < kMaxColorTargets && p.colors[colors].texture)
    {
        Texture *t = p.colors[colors].texture;
        if (!(t->desc().usage & UseRenderTarget) || formatInfo(t->desc().fmt).depth)
            misuse("beginPass", "a colour target is not a render target");
        size(t);
        ++colors;
    }
    if (p.depth)
    {
        if (!(p.depth->desc().usage & UseDepthStencil) || !formatInfo(p.depth->desc().fmt).depth)
            misuse("beginPass", "the depth target is not a depth-stencil target");
        size(p.depth);
    }
    if (w == 0)
        misuse("beginPass", "a pass needs a colour target or a depth target");
    @autoreleasepool {
        endEncoder();
        pass_ = p;
        passOpen_ = true, passResumed_ = false, formatsChecked_ = false;
        passWidth_ = w, passHeight_ = h;
        scissorDirty_ = true; // the scissor is clamped to this pass's size
        render();
    }
}

void CommandListImpl::endPass()
{
    endEncoder();
    passOpen_ = false;
}

id<MTLRenderCommandEncoder> CommandListImpl::render()
{
    if (render_ != nil)
        return render_;
    endEncoder();
    if (passDescriptor_ == nil)
        passDescriptor_ = [MTLRenderPassDescriptor renderPassDescriptor];
    MTLRenderPassDescriptor *pd = passDescriptor_;
    // The first encoder of a pass does the loads the pass asked for; one that continues it after an interruption keeps what the pass has drawn.
    auto load = [&](PassDesc::Load l) { return (l == PassDesc::Clear && !passResumed_) ? MTLLoadActionClear : MTLLoadActionLoad; };
    for (uint32_t i = 0; i < kMaxColorTargets; ++i)
    {
        MTLRenderPassColorAttachmentDescriptor *c = pd.colorAttachments[i];
        const PassDesc::Color &pc = pass_.colors[i];
        if (!pc.texture)
        {
            c.texture = nil;
            continue;
        }
        c.texture = textureOf(pc.texture)->texture;
        c.loadAction = load(pc.load);
        c.storeAction = MTLStoreActionStore;
        c.clearColor = MTLClearColorMake(pc.clear[0], pc.clear[1], pc.clear[2], pc.clear[3]);
    }
    if (pass_.depth)
    {
        id<MTLTexture> t = textureOf(pass_.depth)->texture;
        pd.depthAttachment.texture = t;
        pd.depthAttachment.loadAction = load(pass_.depthLoad);
        pd.depthAttachment.storeAction = MTLStoreActionStore;
        pd.depthAttachment.clearDepth = pass_.clearDepth;
        if (pass_.depth->desc().fmt == Format::D32S8)
        {
            pd.stencilAttachment.texture = t;
            pd.stencilAttachment.loadAction = load(pass_.depthLoad);
            pd.stencilAttachment.storeAction = MTLStoreActionStore;
            pd.stencilAttachment.clearStencil = pass_.clearStencil;
        }
        else
            pd.stencilAttachment.texture = nil;
    }
    else
    {
        pd.depthAttachment.texture = nil;
        pd.stencilAttachment.texture = nil;
    }
    render_ = [cb_ renderCommandEncoderWithDescriptor:pd];
    device_.noteEncoder();
    chainWait(device_.chain(), render_, MTLRenderStageVertex | MTLRenderStageFragment);
    passResumed_ = true;
    bindings_[1].dirty = true;
    pipelineDirty_ = vertexDirty_ = viewportDirty_ = scissorDirty_ = stencilDirty_ = blendDirty_ = true;
    return render_;
}

// ---- state -----------------------------------------------------------------------------------------------------------------------------

void CommandListImpl::setViewport(const Viewport &v)
{
    viewport_ = v, viewportSet_ = true, viewportDirty_ = true;
}

void CommandListImpl::setScissor(const Rect &r)
{
    scissor_ = r, scissorSet_ = true, scissorDirty_ = true;
}

void CommandListImpl::setStencilRef(uint8_t ref)
{
    stencilRef_ = ref, stencilDirty_ = true;
}

void CommandListImpl::setBlendFactor(float value)
{
    blendFactor_ = value, blendSet_ = true, blendDirty_ = true;
}

// `bytes` is checked against the buffer here, but not at draw time: a fetch past `bytes` (a vertex or index beyond the range, a stride that walks off its end) is undefined on Metal,
// where Direct3D 12 reads 0 (the vertex buffer view's SizeInBytes bounds the fetch). Metal's dynamic strides must be a multiple of 4 (setVertexBuffers refuses others as misuse).
void CommandListImpl::setVertexBuffers(uint32_t firstSlot, const VertexBinding *b, uint32_t n)
{
    if (uint64_t(firstSlot) + n > kMaxVertexSlots)
        misuse("setVertexBuffers", "at most 8 vertex buffers");
    for (uint32_t i = 0; i < n; ++i)
    {
        VertexSlot &s = vertex_[firstSlot + i];
        if (!b[i].buffer)
        {
            s = VertexSlot{};
            continue;
        }
        if (b[i].offset > b[i].buffer->bytes() || b[i].bytes > b[i].buffer->bytes() - b[i].offset)
            misuse("setVertexBuffers", "the range is past the buffer");
        if (b[i].stride % 4 != 0)
            misuse("setVertexBuffers", "a stride is a multiple of 4 on Metal");
        s.buffer = static_cast<BufferImpl *>(b[i].buffer)->buffer;
        s.offset = b[i].offset;
        s.stride = b[i].stride;
    }
    vertexDirty_ = true;
}

void CommandListImpl::setIndexBuffer(Buffer *b, uint64_t offset, uint32_t bytes)
{
    if (!b)
    {
        index_ = nil, indexOffset_ = indexBytes_ = 0;
        return;
    }
    if (offset % 4 != 0)
        misuse("setIndexBuffer", "the offset of 32-bit indices is a multiple of 4");
    if (offset > b->bytes() || bytes > b->bytes() - offset)
        misuse("setIndexBuffer", "the range is past the buffer");
    index_ = static_cast<BufferImpl *>(b)->buffer;
    indexOffset_ = offset, indexBytes_ = bytes;
}

// What the open encoder lacks of the list's state.
void CommandListImpl::applyRenderState()
{
    if (pipelineDirty_)
    {
        [render_ setRenderPipelineState:gfx_.state];
        [render_ setDepthStencilState:gfx_.depthStencil];
        [render_ setCullMode:gfx_.cull];
        [render_ setFrontFacingWinding:gfx_.winding];
        [render_ setDepthClipMode:gfx_.clip];
        [render_ setDepthBias:gfx_.depthBias slopeScale:gfx_.slopeScale clamp:0.0f];
        pipelineDirty_ = false;
    }
    if (vertexDirty_)
    {
        for (uint32_t s = 0; s < kMaxVertexSlots; ++s)
        {
            if (!(gfx_.slots & (1u << s)))
                continue;
            const VertexSlot &v = vertex_[s];
            if (v.buffer == nil)
                misuse("draw", "the pipeline reads a vertex slot that has no buffer");
            [render_ setVertexBuffer:v.buffer offset:size_t(v.offset) attributeStride:v.stride atIndex:kVertexBufferIndex + s];
        }
        vertexDirty_ = false;
    }
    if (viewportDirty_)
    {
        if (viewportSet_)
            [render_ setViewport:MTLViewport{viewport_.x, viewport_.y, viewport_.w, viewport_.h, viewport_.minZ, viewport_.maxZ}];
        viewportDirty_ = false;
    }
    if (scissorDirty_)
    {
        scissorEmpty_ = false;
        if (scissorSet_)
        {
            // Metal's scissor lies inside the attachment (a scissor kept from a larger pass is cut); an empty one draws nothing.
            const int32_t l = std::clamp(scissor_.left, 0, int32_t(passWidth_)), t = std::clamp(scissor_.top, 0, int32_t(passHeight_));
            const int32_t r = std::clamp(scissor_.right, l, int32_t(passWidth_)), b = std::clamp(scissor_.bottom, t, int32_t(passHeight_));
            if (r == l || b == t)
                scissorEmpty_ = true;
            else
                [render_ setScissorRect:MTLScissorRect{NSUInteger(l), NSUInteger(t), NSUInteger(r - l), NSUInteger(b - t)}];
        }
        scissorDirty_ = false;
    }
    if (stencilDirty_)
    {
        [render_ setStencilReferenceValue:stencilRef_];
        stencilDirty_ = false;
    }
    if (blendDirty_)
    {
        if (blendSet_)
            [render_ setBlendColorRed:blendFactor_ green:blendFactor_ blue:blendFactor_ alpha:blendFactor_];
        blendDirty_ = false;
    }
}

// ---- draws -----------------------------------------------------------------------------------------------------------------------------

bool CommandListImpl::prepareDraw(const char *call)
{
    if (!passOpen_)
        misuse(call, "no pass is open (beginPass first)");
    if (!gfxSet_ || !bindings_[1].root)
        misuse(call, "no graphics pipeline is set");
    if (!formatsChecked_)
    {
        // Metal validates the pipeline's attachment formats against the pass's; Direct3D 12 does too (at the draw): say what is wrong.
        for (uint32_t i = 0; i < kMaxColorTargets; ++i)
        {
            const bool has = pass_.colors[i].texture != nullptr;
            const MTLPixelFormat want = has ? textureOf(pass_.colors[i].texture)->texture.pixelFormat : MTLPixelFormatInvalid;
            if (gfx_.colors[i] != want)
                misuse(call, "the pipeline's colour formats are not the pass's");
        }
        const MTLPixelFormat depth = pass_.depth ? textureOf(pass_.depth)->texture.pixelFormat : MTLPixelFormatInvalid;
        if (gfx_.depth != depth)
            misuse(call, "the pipeline's depth format is not the pass's");
        formatsChecked_ = true;
    }
    render();
    applyRenderState();
    if (scissorEmpty_)
        return false;
    flushArguments(true);
    return true;
}

void CommandListImpl::draw(uint32_t vertexCount, uint32_t firstVertex, uint32_t instanceCount, uint32_t firstInstance)
{
    if (vertexCount == 0 || instanceCount == 0)
        return;
    @autoreleasepool {
        if (prepareDraw("draw"))
            binding("draw").draw(render_, vertexCount, firstVertex, instanceCount, firstInstance);
    }
}

void CommandListImpl::drawIndexed(uint32_t indexCount, uint32_t firstIndex, int32_t baseVertex, uint32_t instanceCount, uint32_t firstInstance)
{
    if (indexCount == 0 || instanceCount == 0)
        return;
    if (index_ == nil)
        misuse("drawIndexed", "no index buffer is set");
    if ((uint64_t(firstIndex) + indexCount) * 4u > indexBytes_)
        misuse("drawIndexed", "the indices are past the index buffer's range");
    @autoreleasepool {
        if (prepareDraw("drawIndexed"))
            binding("drawIndexed").drawIndexed(render_, indexCount, index_, indexOffset_ + uint64_t(firstIndex) * 4u, baseVertex, instanceCount, firstInstance);
    }
}

} // namespace kamata::rhi::metal
