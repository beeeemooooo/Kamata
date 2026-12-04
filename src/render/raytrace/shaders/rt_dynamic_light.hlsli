// RT LIGHTING L4 (docs/status/rt/l4.md): the light that changes every frame, added to the baked or probed light by the dynamic light's pass (rt_dynamic.hlsl; the same terms in the scene's pixel shaders cost +4.4 ms). KAMATA'S, not the game's (src/render/frontend/rt_lighting_values.h, "the cars' lights"):
//   rtCarLights       the cars' headlights and rear lights (the frame's light list, RT_SLOT_LIGHTS): the strongest few at a pixel, a shadow ray each against everything of the frame; the contribution is ADDED to the surface's
//                     light, so the pixel is albedo x (baked light + the cars' light), and a dark surface lit by a car gets exactly the car's light on its albedo;
//   rtLampShadowLoss  the street lamps are baked at load with the course's occlusion only; at a course pixel the strongest few lamps get a ray against the OBJECTS alone (instance mask 0xE, the small structure), and where an
//                     object blocks a lamp that the course did not, that lamp's own contribution (as the bake computes it: reach x n.L x colour, exposure applied) is what the baked light loses.
// Included after rt_layout.h. Called from rt_dynamic.hlsl's pixel shader; the caller picks the normals.
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/raytrace/rt_layout.h"

struct RtLightGpu
{
    float3 position;
    float range;
    float3 direction;
    float cosOuter;     // -2: a point light
    float3 colour;      // times the strength, the game's level and the bake's exposure
    float cosInner;
};
KAMATA_HEAP_DECLARE_STRUCTURED(RtLightGpu);

// How much of the light reaches a point at `unit` (towards the light) and distance `d`, before the shadow: the square of what is left of the range, and a spot's cone (smooth between the outer and the inner cosine).
float rtCarLightReach(RtLightGpu l, float3 unit, float d)
{
    float a = saturate(1.0 - d / l.range);
    a *= a;
    if (l.cosOuter > -1.5)
    {
        const float c = dot(-unit, l.direction);
        const float s = saturate((c - l.cosOuter) / max(l.cosInner - l.cosOuter, 1e-4));
        a *= s * s * (3.0 - 2.0 * s);
    }
    return a;
}

// Whether anything of `mask`'s instances is between `origin` and `origin + direction * length_`.
bool rtBlockedBy(RaytracingAccelerationStructure tlas, uint mask, float3 origin, float3 direction, float length_)
{
    RayDesc ray;
    ray.Origin = origin;
    ray.Direction = direction;
    ray.TMin = 0.0;
    ray.TMax = length_;
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(tlas, 0, mask, ray);
    while (q.Proceed())
    {
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
            q.CommitNonOpaqueTriangleHit();
    }
    return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
}

// The cars' lights at a surface point `p` with unit shading normal `n` (facing the viewer). `rayNormal` is the unit normal the shadow rays start along (the geometric one where the caller has it). The strongest
// RT_CAR_LIGHTS_PER_PIXEL lights (by reach x n.L x brightness; ties to the lower index) are traced; the sum is their colour x reach x n.L where nothing is in the way.
float3 rtCarLights(uint rtBase, uint count, float3 p, float3 n, float3 rayNormal, float distanceToCamera)
{
    StructuredBuffer<RtLightGpu> lights = KAMATA_HEAP(RtLightGpu, rtBase + RT_SLOT_LIGHTS);
    float bestWeight[RT_CAR_LIGHTS_PER_PIXEL];
    uint bestLight[RT_CAR_LIGHTS_PER_PIXEL];
    uint found = 0;
    for (uint i = 0; i < count; ++i)
    {
        const RtLightGpu l = lights[i];
        const float3 toLight = l.position - p;
        const float d = length(toLight);
        if (d >= l.range || d < 1e-3)
            continue;
        const float3 unit = toLight / d;
        const float facing = dot(n, unit);
        if (facing <= RT_LIGHT_MIN_FACING)
            continue;
        const float w = rtCarLightReach(l, unit, d) * facing * max(l.colour.r, max(l.colour.g, l.colour.b));
        if (w <= RT_CAR_LIGHT_MIN_WEIGHT)
            continue;
        uint at;
        if (found < RT_CAR_LIGHTS_PER_PIXEL)
        {
            at = found;
            ++found;
        }
        else
        {
            if (w <= bestWeight[RT_CAR_LIGHTS_PER_PIXEL - 1])
                continue;
            at = RT_CAR_LIGHTS_PER_PIXEL - 1;   // (the weakest is dropped)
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
    float3 sum = float3(0.0, 0.0, 0.0);
    if (found == 0)
        return sum;
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, rtBase + RT_SLOT_TLAS);
    for (uint k = 0; k < found; ++k)
    {
        const RtLightGpu l = lights[bestLight[k]];
        const float3 toLight = l.position - p;
        const float d = length(toLight);
        const float3 unit = toLight / d;
        const float3 origin = p + rayNormal * (RT_CAR_LIGHT_BIAS + distanceToCamera * RT_CAR_LIGHT_BIAS_PER_DISTANCE) + unit * (RT_CAR_LIGHT_BIAS * 0.5);
        const float length_ = max(d - RT_CAR_LIGHT_CLEARANCE, 0.0);
        if (length_ > 0.0 && rtBlockedBy(tlas, 0xFF, origin, unit, length_))
            continue;
        sum += l.colour * (rtCarLightReach(l, unit, d) * dot(n, unit));
    }
    return sum;
}

// What the baked light of a course pixel loses to the objects' shadows of the street lamps (see the top). `grid` is the lamp grid's origin and cell, `gridDim` its cells along each axis. The strongest
// RT_LAMP_SHADOW_LAMPS lamps within reach are traced against the objects (mask 0xE); where an object blocks one, a second ray against the course alone (mask 1) tells whether the bake had that lamp at all (a course that
// blocks it left no light to remove).
float3 rtLampShadowLoss(uint rtBase, float4 grid, uint4 gridDim, float3 p, float3 n, float3 rayNormal, float distanceToCamera)
{
    StructuredBuffer<uint> cellStart = KAMATA_HEAP(StructUint, rtBase + RT_SLOT_LAMP_CELLS);
    StructuredBuffer<uint> lampOfCell = KAMATA_HEAP(StructUint, rtBase + RT_SLOT_LAMP_INDEX);
    StructuredBuffer<float4> lampData = KAMATA_HEAP(StructFloat4, rtBase + RT_SLOT_LAMP_DATA);   // two a lamp: (position, range), (colour x exposure, 0)
    float bestWeight[RT_LAMP_SHADOW_LAMPS];
    uint bestLamp[RT_LAMP_SHADOW_LAMPS];
    uint found = 0;
    const int3 centre = int3(floor((p - grid.xyz) / grid.w));
    for (int z = centre.z - 1; z <= centre.z + 1; ++z)
    {
        if (z < 0 || z >= int(gridDim.z))
            continue;
        for (int y = centre.y - 1; y <= centre.y + 1; ++y)
        {
            if (y < 0 || y >= int(gridDim.y))
                continue;
            for (int x = centre.x - 1; x <= centre.x + 1; ++x)
            {
                if (x < 0 || x >= int(gridDim.x))
                    continue;
                const uint cell = uint(x) + gridDim.x * (uint(y) + gridDim.y * uint(z));
                for (uint e = cellStart[cell]; e < cellStart[cell + 1u]; ++e)
                {
                    const uint lamp = lampOfCell[e];
                    const float4 head = lampData[lamp * 2u];
                    const float3 toLamp = head.xyz - p;
                    const float d = length(toLamp);
                    if (d >= head.w || d < 1e-3)
                        continue;
                    const float facing = dot(n, toLamp / d);
                    if (facing <= RT_LIGHT_MIN_FACING)
                        continue;
                    float reach = saturate(1.0 - d / head.w);
                    reach *= reach;
                    const float3 colour = lampData[lamp * 2u + 1u].xyz;
                    const float w = reach * facing * max(colour.r, max(colour.g, colour.b));
                    if (w <= RT_LAMP_SHADOW_MIN_WEIGHT)
                        continue;
                    uint at;
                    if (found < RT_LAMP_SHADOW_LAMPS)
                    {
                        at = found;
                        ++found;
                    }
                    else
                    {
                        if (w <= bestWeight[RT_LAMP_SHADOW_LAMPS - 1])
                            continue;
                        at = RT_LAMP_SHADOW_LAMPS - 1;
                    }
                    while (at > 0 && bestWeight[at - 1] < w)
                    {
                        bestWeight[at] = bestWeight[at - 1];
                        bestLamp[at] = bestLamp[at - 1];
                        --at;
                    }
                    bestWeight[at] = w;
                    bestLamp[at] = lamp;
                }
            }
        }
    }
    float3 loss = float3(0.0, 0.0, 0.0);
    if (found == 0)
        return loss;
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, rtBase + RT_SLOT_TLAS);
    for (uint k = 0; k < found; ++k)
    {
        const float4 head = lampData[bestLamp[k] * 2u];
        const float3 toLamp = head.xyz - p;
        const float d = length(toLamp);
        const float3 unit = toLamp / d;
        const float3 origin = p + rayNormal * (RT_CAR_LIGHT_BIAS + distanceToCamera * RT_CAR_LIGHT_BIAS_PER_DISTANCE) + unit * (RT_CAR_LIGHT_BIAS * 0.5);
        const float length_ = max(d - RT_LAMP_CLEARANCE, 0.0);
        if (length_ <= 0.0 || !rtBlockedBy(tlas, 0xE, origin, unit, length_))
            continue;
        if (rtBlockedBy(tlas, 0x1, origin, unit, length_))
            continue;   // (the course blocks it too: the bake's light has none of this lamp)
        float reach = saturate(1.0 - d / head.w);
        reach *= reach;
        loss += lampData[bestLamp[k] * 2u + 1u].xyz * (reach * dot(n, unit));
    }
    return loss;
}
