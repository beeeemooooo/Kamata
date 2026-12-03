// K9 RT2 part 2: the ray-traced local lights (KAMATA'S ADDITION, not the game's: src/render/frontend/rt_light_values.h, docs/behaviour/render-ray-tracing.md). A full-screen pass after the scene: the world position and
// normal of each pixel from the depth (as rt_shadow.hlsl), the lights of the frame's list that reach it (a spot or a point: range, cone, n.L), the strongest few of them, one ray each towards the light: where anything is in
// the way (the closest hit is a car, a prop, a scenery object or the course) the light's contribution is removed; where nothing is, the picture is multiplied by 1 + the light's contribution (so the surface's own baked colour
// is kept and a dark one stays dark). The course never shadows itself: a course surface's ray starts off the surface. Where the contribution was removed by a car, a prop or a scenery object the reactive mask is raised.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rt_layout.h"

cbuffer Root : register(b0)
{
    uint heapBase;      // the ray-tracing set
    uint depthIndex;    // the scene's depth as a texture (heap index)
    uint width;
    uint height;
    float4 inverse0;    // the inverse of the view-projection the depth was drawn with (row matrices)
    float4 inverse1;
    float4 inverse2;
    float4 inverse3;
    float4 cameraAndBias; // xyz: the camera; w: the ray's start offset in world units per unit of distance
    float4 limits;      // x: the offset along the normal (world units, at distance 0), y: the planarity tolerance (relative second difference of an axis's three pixels), z: the clearance before a light, w: the least n.L
    uint4 counts;       // x: the lights in the list, y: the most that light one pixel, z: the phase (0 the course before its glows, 1 cars, props and scenery objects after)
};

struct Light
{
    float3 position;
    float range;
    float3 direction;
    float cosOuter;     // -2: a point light
    float3 colour;
    float cosInner;
};
KAMATA_HEAP_SRV_ARRAY(StructuredBuffer<Light>, RtLight);

float4 worldPoint(float2 ndc, float depth)
{
    const float4 p = ndc.x * inverse0 + ndc.y * inverse1 + depth * inverse2 + inverse3;
    return p / p.w;
}

float4 main_vs(uint id : SV_VertexID) : SV_Position
{
    const float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}

float3 worldAt(Texture2D<float> depth, int2 pixel, out float d)
{
    d = depth.Load(int3(clamp(pixel, int2(0, 0), int2(width - 1, height - 1)), 0));
    const float2 ndc = float2((float(pixel.x) + 0.5) / float(width) * 2.0 - 1.0, 1.0 - (float(pixel.y) + 0.5) / float(height) * 2.0);
    return worldPoint(ndc, d).xyz;
}

struct Out
{
    float4 colour : SV_Target0;     // multiplied into the scene's colour
    float reactive : SV_Target1;    // added to the reactive mask
};

Out untouched()
{
    Out o;
    o.colour = float4(1, 1, 1, 1);
    o.reactive = 0.0;
    return o;
}

// How much of the light reaches a point at `toLight` (its length `d`), before the shadow: the square of what is left of the range, and a spot's cone (smooth between the outer and the inner cosine).
float reach(Light l, float3 toLightUnit, float d)
{
    float a = saturate(1.0 - d / l.range);
    a *= a;
    if (l.cosOuter > -1.5)
    {
        const float c = dot(-toLightUnit, l.direction);
        const float s = saturate((c - l.cosOuter) / max(l.cosInner - l.cosOuter, 1e-4));
        a *= s * s * (3.0 - 2.0 * s);
    }
    return a;
}

Out main_ps(float4 position : SV_Position)
{
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, depthIndex);
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, heapBase + RT_SLOT_TLAS);
    StructuredBuffer<Light> lights = KAMATA_HEAP(RtLight, heapBase + RT_SLOT_LIGHTS);
    const int2 pixel = int2(position.xy);
    float d0, dx0, dx1, dy0, dy1;
    const float3 p = worldAt(depth, pixel, d0);
    if (d0 <= 0.0)
        return untouched();   // the sky
    if (pixel.x < 1 || pixel.y < 1 || pixel.x >= int(width) - 1 || pixel.y >= int(height) - 1)
        return untouched();   // the picture's border
    if (counts.z == 1u)
    {
        // Phase 1 lights the surfaces of cars, props and scenery objects only (the course was lit in phase 0, before its glows). Is this pixel one? An object (instance mask 0xE: not the course) on the view ray, up to a
        // little past the point: the depth is the nearest surface, so one there means the pixel is its.
        const float3 along = p - cameraAndBias.xyz;
        const float alongLength = length(along);
        RayDesc view;
        view.Origin = cameraAndBias.xyz;
        view.Direction = along / alongLength;
        view.TMin = 0.0;
        view.TMax = alongLength * 1.01 + 2.0;
        RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> v;
        v.TraceRayInline(tlas, 0, 0xE, view);
        while (v.Proceed())
        {
            if (v.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
                v.CommitNonOpaqueTriangleHit();
        }
        if (v.CommittedStatus() != COMMITTED_TRIANGLE_HIT)
            return untouched();
    }
    // As rt_shadow.hlsl: central differences, and only where each axis's three pixels lie on one plane (limits.y: the relative second difference allowed).
    const float3 px0 = worldAt(depth, pixel + int2(-1, 0), dx0), px1 = worldAt(depth, pixel + int2(1, 0), dx1);
    const float3 py0 = worldAt(depth, pixel + int2(0, -1), dy0), py1 = worldAt(depth, pixel + int2(0, 1), dy1);
    const float3 ax0 = p - px0, ax1 = px1 - p, ay0 = p - py0, ay1 = py1 - p;
    if (length(ax1 - ax0) > limits.y * max(length(ax0), length(ax1)) || length(ay1 - ay0) > limits.y * max(length(ay0), length(ay1)))
        return untouched();
    const float3 toCamera = cameraAndBias.xyz - p;
    const float distanceToCamera = length(toCamera);
    float3 n = cross(px1 - px0, py1 - py0);
    const float nLength = length(n);
    if (nLength < 1e-12)
        return untouched();
    n /= nLength;
    if (dot(n, toCamera) < 0.0)
        n = -n;

    // The strongest lights at this pixel (a few: the cost is a ray each), by their reach times n.L times their brightness.
    const uint most = min(counts.y, 8u);
    float bestWeight[8];
    uint bestLight[8];
    uint found = 0;
    for (uint i = 0; i < counts.x; ++i)
    {
        const Light l = lights[i];
        const float3 toLight = l.position - p;
        const float d = length(toLight);
        if (d >= l.range || d < 1e-3)
            continue;
        const float3 unit = toLight / d;
        const float facing = dot(n, unit);
        if (facing <= limits.w)
            continue;
        const float w = reach(l, unit, d) * facing * max(l.colour.r, max(l.colour.g, l.colour.b));
        if (w <= 0.03)   // (under 3 percent of a brightening: not seen, and not worth a ray)
            continue;
        // insertion into the list of the strongest
        uint at;
        if (found < most)
        {
            at = found;
            ++found;
        }
        else
        {
            if (w <= bestWeight[most - 1])
                continue;
            at = most - 1;   // (the weakest is dropped)
        }
        while (at > 0 && bestWeight[at - 1] < w)
        {
            bestWeight[at] = bestWeight[at - 1];
            bestLight[at] = bestLight[at - 1];
            --at;
        }
        bestWeight[at] = w;
        bestLight[at] = i;
    }
    if (found == 0)
        return untouched();

    StructuredBuffer<uint4> info = KAMATA_HEAP(StructUint4, heapBase + RT_SLOT_INFO);
    float3 sum = 0.0;
    float marked = 0.0;
    for (uint k = 0; k < found; ++k)
    {
        const Light l = lights[bestLight[k]];
        const float3 toLight = l.position - p;
        const float d = length(toLight);
        const float3 unit = toLight / d;
        const float3 origin = p + n * (limits.x + distanceToCamera * cameraAndBias.w) + unit * (limits.x * 0.5);
        const float length_ = max(d - limits.z, 0.0);
        bool blocked = false;
        if (length_ > 0.0)
        {
            RayDesc ray;
            ray.Origin = origin;
            ray.Direction = unit;
            ray.TMin = 0.0;
            ray.TMax = length_;
            RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> q;
            q.TraceRayInline(tlas, 0, 0xFF, ray);
            while (q.Proceed())
            {
                if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
                    q.CommitNonOpaqueTriangleHit();
            }
            if (q.CommittedStatus() == COMMITTED_TRIANGLE_HIT)
            {
                blocked = true;
                if (info[q.CommittedInstanceIndex()].x == 1u)
                    marked = 1.0;   // a car took the light: its shadow moves against the road
            }
        }
        if (!blocked)
            sum += l.colour * reach(l, unit, d) * dot(n, unit);
    }
    Out o;
    o.colour = float4(1.0 + sum, 1.0);
    o.reactive = marked;
    return o;
}
