// RT LIGHTING L3 (docs/status/rt/l3.md): the light of a car, a prop or a scenery object. Included by scene.hlsl only when it is compiled with KAMATA_RT_OBJECTS (the executor's variant of the scene pipelines for the
// car-shaded passes, made only with RT lighting on): the default shader is not changed. Kamata's light, not the game's four directional ones:
//   probe  the ambient cube of the light that reaches the object's centre (rt_probe.hlsl, one per transform of the frame), by the normal: the sky, the course's bounce and the tunnel's walls;
//   sun    the frame's one sun (lit constants' first light: the lowered sun the course is baked with) times n.L (per vertex), times a shadow ray per pixel against everything of the frame;
//   lamps  the object's nearest street lamps (chosen by the probe pass), reach x n.L x colour at the vertex, no shadow ray.
// The result times the material's class factor (the course's: `RT_SLOT_FACTORS`; 1 where the course pipeline has none) is the light the object's texture and paint are multiplied by.
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/raytrace/rt_layout.h"
#include "render/raytrace/shaders/rt_probe_layout.hlsli"

#define RT_NO_LAMP 0xFFFFFFFFu

// The ambient cube's light for a unit normal.
float3 rtProbeLight(RtProbeGpu probe, float3 n)
{
    const float3 s = n * n;
    return s.x * (n.x >= 0.0 ? probe.cube[0].xyz : probe.cube[1].xyz)
         + s.y * (n.y >= 0.0 ? probe.cube[2].xyz : probe.cube[3].xyz)
         + s.z * (n.z >= 0.0 ? probe.cube[4].xyz : probe.cube[5].xyz);
}

// The probe's nearest lamps at a point of the object: (1 - d / range)^2 x n.L x the lamp's colour (exposure and strength folded in), no shadow.
float3 rtLampLight(uint rtBase, RtProbeGpu probe, float3 position, float3 n)
{
    StructuredBuffer<float4> lamps = KAMATA_HEAP(StructFloat4, rtBase + RT_SLOT_LAMP_DATA);
    float3 sum = float3(0, 0, 0);
    [unroll] for (uint k = 0; k < 4; ++k)
    {
        const uint lamp = probe.lamps[k];
        if (lamp == RT_NO_LAMP)
            continue;
        const float4 head = lamps[lamp * 2u];
        const float3 toLamp = head.xyz - position;
        const float d = length(toLamp);
        if (d >= head.w || d < 1e-3)
            continue;
        const float facing = dot(n, toLamp / d);
        if (facing <= RT_LIGHT_MIN_FACING)
            continue;
        float reach = saturate(1.0 - d / head.w);
        reach *= reach;
        sum += lamps[lamp * 2u + 1u].xyz * (reach * facing);
    }
    return sum;
}

// Whether the sun reaches a surface point: one ray against every instance (the course, the cars, the props, the scenery: alpha-tested geometry counts as solid). The start is moved along the surface's geometric normal
// (from the screen derivatives of its place; `bias` and `biasPerDistance` as the K9 pass has them), so it clears the surface itself. Called from uniform control flow (the derivatives).
float rtSunVisibility(uint rtBase, float3 position, float3 geometricNormal, float3 toSun, float distanceToCamera, float bias, float biasPerDistance)
{
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, rtBase + RT_SLOT_TLAS);
    RayDesc ray;
    ray.Origin = position + geometricNormal * (bias + distanceToCamera * biasPerDistance);
    ray.Direction = toSun;
    ray.TMin = 0.0;
    ray.TMax = 60000.0;
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(tlas, 0, 0xFF, ray);
    while (q.Proceed())
    {
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
            q.CommitNonOpaqueTriangleHit();
    }
    return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? 0.0 : 1.0;
}
