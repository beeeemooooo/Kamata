// The ray-tracing module's check picture (K9 RT1): one primary ray per pixel from the camera into the frame's top-level structure, drawn as the distance to the first hit, the instance hit or the material hit. It is not a
// feature: it shows that the structure matches the scene, by the same facts the shadows and reflections will trace.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rt_layout.h"

cbuffer Root : register(b0)
{
    uint heapBase;
    uint width;
    uint height;
    uint mode;
    float4 inverse0; // the rows of the inverse of the unjittered view-projection (the game's row matrices: a clip-space row times it gives a world point)
    float4 inverse1;
    float4 inverse2;
    float4 inverse3;
    uint paletteBase; // RT_VIEW_CLASS: the heap index of the palette (a StructuredBuffer<uint> of its own set), and how many materials it holds (0: none, drawn olive)
    uint paletteCount;
};

struct RtRowGpu
{
    int baseVertex;
    uint firstIndex;
    uint material;
    uint mesh;
};
KAMATA_HEAP_DECLARE_STRUCTURED(RtRowGpu);
struct RtInfoGpu
{
    uint kind;
    uint object;
    uint part;
    uint firstRow;
};
KAMATA_HEAP_DECLARE_STRUCTURED(RtInfoGpu);

float4 worldPoint(float2 ndc, float depth)
{
    const float4 p = ndc.x * inverse0 + ndc.y * inverse1 + depth * inverse2 + inverse3;
    return p / p.w;
}

float hashOf(uint v)
{
    v ^= v >> 16;
    v *= 0x7feb352du;
    v ^= v >> 15;
    v *= 0x846ca68bu;
    v ^= v >> 16;
    return float(v & 0xFFFFu) / 65535.0;
}

float3 kindColour(uint kind)
{
    const float3 colours[4] = {float3(0.55, 0.6, 0.7), float3(0.9, 0.25, 0.2), float3(0.2, 0.8, 0.3), float3(0.9, 0.8, 0.2)};
    return colours[kind & 3];
}

// RT M4: the class colour of a material (the host packed one RGB per material: the class's, the unclassified one's or the untextured one's), indexed by the geometry row's material. (Not through RT_SLOT_MATERIAL_MAP: the frame fills that map only with ray-traced reflections on, and an animated variant has its base's class in the palette anyway.)
// A material outside the palette (or no palette at all) is olive (kNoDataColour in rt_material_palette.cpp): not a class and not a result. A faint distance cue keeps the shapes readable.
float3 classColour(uint material, float depth)
{
    if (paletteCount == 0)
        return float3(0.502, 0.502, 0.0);
    StructuredBuffer<uint> palette = KAMATA_HEAP(StructUint, paletteBase);
    if (material >= paletteCount)
        return float3(0.502, 0.502, 0.0);
    const uint packed = palette[material];
    const float3 rgb = float3(float(packed & 255u), float((packed >> 8) & 255u), float((packed >> 16) & 255u)) / 255.0;
    return rgb * (1.0 - 0.35 * pow(saturate(depth), 0.35));
}

[numthreads(8, 8, 1)] void main_cs(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= width || id.y >= height)
        return;
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, heapBase + RT_SLOT_TLAS);
    StructuredBuffer<RtRowGpu> rows = KAMATA_HEAP(RtRowGpu, heapBase + RT_SLOT_ROWS);
    StructuredBuffer<RtInfoGpu> info = KAMATA_HEAP(RtInfoGpu, heapBase + RT_SLOT_INFO);
    RWTexture2D<float4> output = KAMATA_HEAP(RwTex2DFloat4, heapBase + RT_SLOT_DEBUG);

    const float2 ndc = float2((float(id.x) + 0.5) / float(width) * 2.0 - 1.0, 1.0 - (float(id.y) + 0.5) / float(height) * 2.0);
    const float3 nearPoint = worldPoint(ndc, 1.0).xyz; // reversed depth: 1 at the near plane
    const float3 farPoint = worldPoint(ndc, 0.0).xyz;
    RayDesc ray;
    ray.Origin = nearPoint;
    ray.Direction = normalize(farPoint - nearPoint);
    ray.TMin = 0.0;
    ray.TMax = length(farPoint - nearPoint);

    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(tlas, 0, 0xFF, ray);
    while (q.Proceed())
    {
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
            q.CommitNonOpaqueTriangleHit(); // the alpha test is the shading's; the structure check takes every candidate
    }

    float3 colour = float3(0.02, 0.02, 0.06);
    if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
    {
        const RtInfoGpu who = info[q.CommittedInstanceIndex()];
        if (mode == RT_VIEW_DISTANCE)
            colour = pow(saturate(q.CommittedRayT() / ray.TMax), 0.35).xxx;
        else if (mode == RT_VIEW_CLASS)
            colour = classColour(rows[q.CommittedInstanceID() + q.CommittedGeometryIndex()].material, q.CommittedRayT() / ray.TMax);
        else if (mode == RT_VIEW_INSTANCE)
            colour = kindColour(who.kind) * (0.45 + 0.55 * hashOf((who.object & 0xFFFFu) * 31u + who.part));
        else
            colour = float3(hashOf(rows[q.CommittedInstanceID() + q.CommittedGeometryIndex()].material * 3u + 1u), hashOf(rows[q.CommittedInstanceID() + q.CommittedGeometryIndex()].material * 5u + 2u),
                            hashOf(rows[q.CommittedInstanceID() + q.CommittedGeometryIndex()].material * 7u + 3u));
    }
    output[id.xy] = float4(colour, 1.0);
}
