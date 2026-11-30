// Kamata (not from Fukami): acceleration structures on Direct3D 12 (DXR 1.1), added in the K0 import of the RHI.
// Results live in buffers that are never handed to the use() state tracker and stay in the acceleration-structure state.
#include "rhi/d3d12/d3d12_impl.h"

#include <algorithm>

namespace kamata::rhi::d3d12 {

static_assert(sizeof(AccelInstance) == sizeof(D3D12_RAYTRACING_INSTANCE_DESC), "AccelInstance mirrors the API record");

namespace {

ComPtr<ID3D12Resource> deviceBuffer(ID3D12Device *device, UINT64 bytes, D3D12_RESOURCE_STATES state)
{
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = std::max<UINT64>(bytes, 256);
    rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    ComPtr<ID3D12Resource> r;
    GPU_ALLOC(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, state, nullptr, IID_PPV_ARGS(&r)), "an acceleration structure buffer", rd.Width);
    return r;
}

// The 8 bytes the compacted size is copied to for the CPU.
ComPtr<ID3D12Resource> readbackBuffer(ID3D12Device *device, UINT64 bytes)
{
    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = bytes;
    rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> r;
    GPU_CHECK(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&r)));
    return r;
}

// Sizes the structure and allocates its result and scratch buffers (and, for a compactable one, the size's). a->inputs must be complete.
std::shared_ptr<AccelStruct> allocate(DeviceImpl &d, std::shared_ptr<AccelImpl> a, bool wantSize = false)
{
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
    d.dev5()->GetRaytracingAccelerationStructurePrebuildInfo(&a->inputs, &info);
    a->resultBytes = info.ResultDataMaxSizeInBytes;
    a->result = deviceBuffer(d.dev(), info.ResultDataMaxSizeInBytes, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
    a->scratch = deviceBuffer(d.dev(), std::max(info.ScratchDataSizeInBytes, info.UpdateScratchDataSizeInBytes),
                              D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    if (wantSize)
    {
        a->sizeBuf = deviceBuffer(d.dev(), 8, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        a->sizeRead = readbackBuffer(d.dev(), 8);
        GPU_CHECK(a->sizeRead->Map(0, nullptr, &a->sizeMapped));
        *static_cast<uint64_t *>(a->sizeMapped) = 0;
    }
    return a;
}

} // namespace

std::shared_ptr<AccelStruct> DeviceImpl::createBlas(const BlasDesc &d)
{
    if (!device5_ || !caps_.rayQuery)
        return nullptr;
    auto a = std::make_shared<AccelImpl>();
    for (uint32_t i = 0; i < d.geometryCount; ++i)
    {
        const TriangleGeometry &g = d.geometry[i];
        if (!g.vertices)
            fail(kLimitExceeded, "createBlas: geometry without a vertex buffer", __FILE__, __LINE__);
        a->keep.push_back(g.vertices->shared_from_this());
        if (g.indices)
            a->keep.push_back(g.indices->shared_from_this());
        if ((g.vertexOffset | g.indexOffset) & 3)
            fail(kLimitExceeded, "createBlas: a vertex or index offset that is not a multiple of 4", __FILE__, __LINE__);
        if (g.vertexOffset + uint64_t(g.vertexCount) * g.vertexStride > g.vertices->bytes() ||
            (g.indices && g.indexOffset + uint64_t(g.indexCount) * 4 > g.indices->bytes()))
            fail(kLimitExceeded, "createBlas: a geometry reaches past the end of its buffer", __FILE__, __LINE__);
        D3D12_RAYTRACING_GEOMETRY_DESC gd{};
        gd.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
        gd.Flags = g.opaque ? D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE : D3D12_RAYTRACING_GEOMETRY_FLAG_NONE;
        gd.Triangles.VertexBuffer.StartAddress = static_cast<BufferImpl *>(g.vertices)->va + g.vertexOffset;
        gd.Triangles.VertexBuffer.StrideInBytes = g.vertexStride;
        gd.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;
        gd.Triangles.VertexCount = g.vertexCount;
        if (g.indices)
        {
            gd.Triangles.IndexBuffer = static_cast<BufferImpl *>(g.indices)->va + g.indexOffset;
            gd.Triangles.IndexFormat = DXGI_FORMAT_R32_UINT;
            gd.Triangles.IndexCount = g.indexCount;
        }
        a->geometry.push_back(gd);
    }
    a->inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    a->canUpdate = d.allowUpdate;
    a->inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE |
                      (d.allowUpdate ? D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE
                                     : D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_NONE) |
                      (d.allowCompaction ? D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_COMPACTION
                                         : D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_NONE);
    a->inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    a->inputs.NumDescs = UINT(a->geometry.size());
    a->inputs.pGeometryDescs = a->geometry.data();
    return allocate(*this, std::move(a), d.allowCompaction);
}

std::shared_ptr<AccelStruct> DeviceImpl::createCompactedBlas(const AccelStruct &built)
{
    const uint64_t bytes = built.compactedBytes();
    if (!device5_ || bytes == 0)
        return nullptr;
    auto a = std::make_shared<AccelImpl>();
    a->compacted = true;
    a->resultBytes = bytes;
    a->result = deviceBuffer(dev(), bytes, D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
    return a;
}

std::shared_ptr<AccelStruct> DeviceImpl::createTlas(const TlasDesc &d)
{
    if (!device5_ || !caps_.rayQuery)
        return nullptr;
    if (!d.instances)
        fail(kLimitExceeded, "createTlas: no instance buffer", __FILE__, __LINE__);
    auto a = std::make_shared<AccelImpl>();
    a->top = true;
    a->keep.push_back(d.instances->shared_from_this());
    for (uint32_t i = 0; i < d.blasCount; ++i)
        a->keep.push_back(d.blas[i]->shared_from_this());
    a->canUpdate = d.allowUpdate;
    a->inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    a->inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE |
                      (d.allowUpdate ? D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE
                                     : D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_NONE);
    a->inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
    a->inputs.NumDescs = d.count;
    a->inputs.InstanceDescs = static_cast<BufferImpl *>(d.instances)->va;
    return allocate(*this, std::move(a));
}

void CommandListImpl::buildAccel(AccelStruct *as, bool update)
{
    AccelImpl *a = static_cast<AccelImpl *>(as);
    if (!cl4_)
        fail(kLimitExceeded, "buildAccel without raytracing support", __FILE__, __LINE__);
    if (a->compacted)
        fail(kLimitExceeded, "buildAccel on a compacted structure", __FILE__, __LINE__);
    if (update && !a->canUpdate)
        fail(kLimitExceeded, "buildAccel(update) on a structure made without allowUpdate", __FILE__, __LINE__);
    if (update && !a->built)
        fail(kLimitExceeded, "buildAccel(update) before a full build of the structure", __FILE__, __LINE__);
    if (!update)
        a->built = true;
    flushBarriers(); // the transitions of what the build reads (use() before) are in effect
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC bd{};
    bd.Inputs = a->inputs;
    if (!a->top)
        bd.Inputs.pGeometryDescs = a->geometry.data();
    bd.DestAccelerationStructureData = a->result->GetGPUVirtualAddress();
    bd.ScratchAccelerationStructureData = a->scratch->GetGPUVirtualAddress();
    if (update)
    {
        bd.Inputs.Flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE;
        bd.SourceAccelerationStructureData = a->result->GetGPUVirtualAddress();
    }
    if (a->sizeBuf && !update)
    {
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_DESC pb{};
        pb.InfoType = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_COMPACTED_SIZE;
        pb.DestBuffer = a->sizeBuf->GetGPUVirtualAddress();
        cl4_->BuildRaytracingAccelerationStructure(&bd, 1, &pb);
    }
    else
        cl4_->BuildRaytracingAccelerationStructure(&bd, 0, nullptr);
}

void CommandListImpl::queryCompactedSize(AccelStruct *as)
{
    AccelImpl *a = static_cast<AccelImpl *>(as);
    if (!a->sizeBuf)
        fail(kLimitExceeded, "queryCompactedSize on a structure made without allowCompaction", __FILE__, __LINE__);
    auto transition = [&](D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = a->sizeBuf.Get();
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = from;
        b.Transition.StateAfter = to;
        addBarrier(b);
    };
    transition(D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
    flushBarriers();
    cl_->CopyBufferRegion(a->sizeRead.Get(), 0, a->sizeBuf.Get(), 0, 8);
    transition(D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    flushBarriers();
}

void CommandListImpl::compactAccel(AccelStruct *dst, AccelStruct *src)
{
    if (!cl4_)
        fail(kLimitExceeded, "compactAccel without raytracing support", __FILE__, __LINE__);
    AccelImpl *d = static_cast<AccelImpl *>(dst), *s = static_cast<AccelImpl *>(src);
    if (!d->compacted || s->top || !s->built)
        fail(kLimitExceeded, "compactAccel needs a built bottom-level source and a createCompactedBlas destination", __FILE__, __LINE__);
    flushBarriers();
    cl4_->CopyRaytracingAccelerationStructure(d->result->GetGPUVirtualAddress(), s->result->GetGPUVirtualAddress(),
                                              D3D12_RAYTRACING_ACCELERATION_STRUCTURE_COPY_MODE_COMPACT);
}

void CommandListImpl::accelBarrier(AccelStruct *as)
{
    // Both buffers: the result for what reads the structure next, the scratch for the next build that reuses it.
    AccelImpl *a = static_cast<AccelImpl *>(as);
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    b.UAV.pResource = a->result.Get();
    addBarrier(b);
    b.UAV.pResource = a->scratch.Get();
    addBarrier(b);
}

} // namespace kamata::rhi::d3d12
