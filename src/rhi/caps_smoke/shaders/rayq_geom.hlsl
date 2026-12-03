// Inline ray query (DXR 1.1) that honours the geometry's opaque flag: one vertical ray per grid cell. An opaque triangle is committed by the
// hardware; a candidate of a non-opaque geometry is committed only when the root constant `acceptNonOpaque` is set. The result is the
// instance id in the low 16 bits and the geometry index in the next 8, or CAPS_NO_HIT.
#include "rhi/shaders/rhi_heap.hlsli"
#include "caps_layout.h"

cbuffer Root : register(b0) { uint heapBase; uint acceptNonOpaque; };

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

    RayQuery<RAY_FLAG_NONE> q;
    q.TraceRayInline(tlas, 0, 0xFF, r);
    while (q.Proceed())
    {
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE && acceptNonOpaque != 0)
            q.CommitNonOpaqueTriangleHit();
    }

    uint v = CAPS_NO_HIT;
    if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
        v = q.CommittedInstanceID() | (q.CommittedGeometryIndex() << 16);
    hit[id.y * CAPS_GRID + id.x] = v;
}
