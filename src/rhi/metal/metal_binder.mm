// rhi/metal/metal_binder.mm -- the command list's binder, shared by compute and render: bindLayout, setPipeline, setConstants, setBuffer, and the argument ring
// (K13 phase 2, slices B1 and B2; moved out of metal_compute.mm in the review of B2). Written fresh for Kamata; the Direct3D 12 backend
// (d3d12_commands.cpp) is the reference for what each call means. The compute dispatch is metal_compute.mm; the render half (passes, state, draws) is metal_graphics.mm.
//
// The top-level argument buffer. The converter lays a layout's root parameters, the heap's table and the samplers' table out in one buffer that every dispatch and draw binds at
// kIRArgumentBufferBindPoint (metal_root_signature.h: where each part sits is read from the converter), for the vertex and fragment stages of a draw alike. The list keeps one
// such buffer per kind (compute, graphics: each with its own current layout, as gpu.h has it) as a CPU shadow; setConstants and setBuffer write into the active kind's, and a
// dispatch or a draw copies the shadow into the list's upload ring when anything changed since the last copy of the open encoder. The ring is a Shared MTLBuffer
// of 64 KiB, doubled when a list outgrows it; the GPU reads it later than the CPU writes it, so a list (with its ring) is handed out again only after the fence of its last
// submission (DeviceImpl::begin).

#import <Metal/Metal.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "rhi/metal/metal_impl.h"

namespace kamata::rhi::metal {

namespace {

constexpr uint64_t kRingBytes = 64 * 1024;
constexpr uint32_t kRingAlignment = 16;

} // namespace

BindingModel &CommandListImpl::binding(const char *call) const
{
    BindingModel *b = device_.bindingModel();
    if (!b)
        unsupported((std::string(call) + " (this build has no Metal Shader Converter)").c_str());
    return *b;
}

// ---- binding ---------------------------------------------------------------------------------------------------------------------------

void CommandListImpl::bindLayout(const Layout &l)
{
    Binding &b = bindings_[l.graphics ? 1 : 0];
    if (!b.root || !sameBindings(b.root->layout(), l))
    {
        // Another layout of this kind starts with nothing bound; the same one again keeps its bindings.
        b.clear();
        b.root = binding("bindLayout").rootSignature(l);
        const ArgumentLayout &a = b.root->arguments();
        b.shadow.assign(a.bytes, 0);
        const uint64_t heap = binding("bindLayout").heapAddress(), samplers = binding("bindLayout").samplerTableAddress();
        std::memcpy(b.shadow.data() + a.heapTableOffset, &heap, sizeof heap);
        std::memcpy(b.shadow.data() + a.samplerTableOffset, &samplers, sizeof samplers);
        if (l.graphics)
            gfxSet_ = false, formatsChecked_ = false; // a pipeline of the other layout no longer fits; setPipeline binds its own
        else
            pipeline_ = nil;
    }
    active_ = &b;
}

const Param &CommandListImpl::rootParam(uint8_t reg, ParamKind kind, const char *call) const
{
    if (!active_ || !active_->root)
        misuse(call, "no layout is bound (bindLayout or setPipeline first)");
    const Layout &l = active_->root->layout();
    for (uint8_t p = 0; p < l.paramCount; ++p)
        if (l.params[p].reg == reg && l.params[p].kind == kind)
            return l.params[p];
    misuse(call, "the bound layout has no such parameter");
}

void CommandListImpl::setPipeline(Pipeline *p)
{
    if (!p)
        misuse("setPipeline", "no pipeline");
    bindLayout(p->layout());
    if (p->graphics())
    {
        gfx_ = static_cast<GraphicsPipelineImpl *>(p)->fixed;
        gfxSet_ = true, pipelineDirty_ = true, vertexDirty_ = true, formatsChecked_ = false;
    }
    else
    {
        PipelineImpl *pi = static_cast<PipelineImpl *>(p);
        pipeline_ = pi->state;
        threadgroup_ = pi->threadgroup;
    }
}

void CommandListImpl::setConstants(uint8_t reg, const void *data, uint32_t words, uint32_t firstWord)
{
    const Param &p = rootParam(reg, ParamKind::Constants, "setConstants");
    if (uint64_t(firstWord) + words > p.words)
        misuse("setConstants", "the words are past the register's constants");
    const uint32_t at = active_->root->arguments().paramOffset[&p - active_->root->layout().params] + firstWord * 4u;
    std::memcpy(active_->shadow.data() + at, data, size_t(words) * 4u);
    active_->dirty = true;
}

void CommandListImpl::setBuffer(uint8_t reg, Buffer *b, uint64_t offset, bool writable)
{
    const Param &p = rootParam(reg, writable ? ParamKind::RwBuffer : ParamKind::Buffer, "setBuffer");
    const uint32_t index = uint32_t(&p - active_->root->layout().params);
    uint64_t address = 0; // a root buffer has no null descriptor: a shader must not read it
    id<MTLBuffer> buffer = nil;
    if (b)
    {
        if (offset >= b->bytes())
            misuse("setBuffer", "the offset is past the buffer");
        if (writable && !(b->desc().usage & UseShaderWrite))
            misuse("setBuffer", "a writable root buffer needs a buffer made with UseShaderWrite");
        buffer = static_cast<BufferImpl *>(b)->buffer;
        address = buffer.gpuAddress + offset;
    }
    std::memcpy(active_->shadow.data() + active_->root->arguments().paramOffset[index], &address, sizeof address);
    active_->dirty = true;
}

// ---- dispatch --------------------------------------------------------------------------------------------------------------------------

uint8_t *CommandListImpl::ringAlloc(uint32_t bytes, uint32_t &offset)
{
    const uint64_t at = (ringOffset_ + kRingAlignment - 1) / kRingAlignment * kRingAlignment;
    if (ring_ == nil || at + bytes > ring_.length)
    {
        // The old ring stays alive in the command buffer that bound it; the new one is twice as long.
        ringBytes_ = std::max({ringBytes_ * (ring_ != nil ? 2 : 1), kRingBytes, uint64_t(bytes)});
        ring_ = [device_.device() newBufferWithLength:size_t(ringBytes_) options:MTLResourceStorageModeShared];
        if (ring_ == nil)
            failAllocation(kOutOfMemory, "the argument ring", ringBytes_, __FILE__, __LINE__);
        ring_.label = @"Kamata argument ring";
        ringOffset_ = 0;
        return ringAlloc(bytes, offset);
    }
    offset = uint32_t(at);
    ringOffset_ = at + bytes;
    return static_cast<uint8_t *>(ring_.contents) + at;
}

void CommandListImpl::flushArguments(bool graphics)
{
    Binding &b = bindings_[graphics ? 1 : 0];
    if (!b.dirty)
        return;
    uint32_t offset = 0;
    std::memcpy(ringAlloc(uint32_t(b.shadow.size()), offset), b.shadow.data(), b.shadow.size());
    if (graphics)
    {
        [render_ setVertexBuffer:ring_ offset:offset atIndex:kArgumentBufferIndex];
        [render_ setFragmentBuffer:ring_ offset:offset atIndex:kArgumentBufferIndex];
    }
    else
        [compute_ setBuffer:ring_ offset:offset atIndex:kArgumentBufferIndex];
    b.dirty = false;
}

} // namespace kamata::rhi::metal
