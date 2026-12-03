// Inline ray query (DXR 1.1) from a compute shader: one vertical ray per grid
// cell, away from triangle edges (offset 0.37 of a cell), writing the instance
// id it hits or CAPS_NO_HIT.
#include "rhi/shaders/rhi_heap.hlsli"
#include "caps_layout.h"

// The heap index where the descriptor set starts.
cbuffer Root : register(b0) { uint heapBase; };

[numthreads(8, 8, 1)]
void main_cs(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= CAPS_GRID || id.y >= CAPS_GRID) return;
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, heapBase + CAPS_TLAS_INDEX);
    RWStructuredBuffer<uint> hit = KAMATA_HEAP(RwStructUint, heapBase + CAPS_HIT_INDEX);

    RayDesc r;
    r.Origin = float3(id.x + 0.37, 20.0, id.y + 0.37);
    r.Direction = float3(0.0, -1.0, 0.0);
    r.TMin = 0.001;
    r.TMax = 100.0;

    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(tlas, 0, 0xFF, r);
    while (q.Proceed()) {}

    uint v = CAPS_NO_HIT;
    if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT) v = q.CommittedInstanceID();
    hit[id.y * CAPS_GRID + id.x] = v;
}
