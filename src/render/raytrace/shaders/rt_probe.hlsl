// RT LIGHTING L3: the objects' irradiance probes (KAMATA'S ADDITION, docs/status/rt/l3.md). One thread per object transform the frame's lit draws use (the list is in the ray-tracing set), a serial loop over the CPU's fixed
// set of directions (RT_SLOT_PROBE_TABLE: rt_probe_set.cpp): a group of 64 lanes a probe, a ray a lane, the lanes' answers added up by one lane in the table's order (group memory, no atomic): deterministic. From a point a little above the transform's origin each direction is traced against THE COURSE ALONE (instance
// mask 1: the origin is inside the object's own mesh); a ray that hits the course reads the course's baked light at the hit (the stream, the side facing the ray, interpolated over the triangle) times the material's bounce
// albedo (its texture's mean colour times its class factor: what L2b's bounce uses); a ray that escapes reads the hemisphere's colour in its direction (the bake's sky and ground, horizon bias, exposure). The radiance is
// reduced to an ambient cube by the table's weights. The thread also picks the object's nearest street lamps (the bake's grid, the 27 cells around the point; ties by lamp index) for the shader's analytic lamp light.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rt_layout.h"

cbuffer Root : register(b0)
{
    uint4 ids;                  // x: the ray-tracing set, y: the descriptor of the scene's transforms (StructuredBuffer of the world matrix pairs), z: the probes to make, w: the rays of the set
    float4 skyAndLift;          // xyz: the sky colour times the exposure; w: the start's lift above the transform's origin (the world's up is -y)
    float4 groundAndBias;       // xyz: the ground colour times the exposure; w: the hemisphere's horizon bias
    float4 gridOriginAndCell;   // xyz: the lamp grid's origin; w: a cell's width
    uint4 gridDim;              // xyz: cells along each axis; w: the lamps
    float4 params;              // x: the rays' length, y: the probe's strength, z: a lamp's range
    float4 tunnel;              // x, y: the mean tunnel weight of the vertices the rays hit, below which a probe is in the open and from which it is fully in a tunnel; z: the tunnel's gain on the probe's light
    float4 fill;                // xyz: the vertical-face fill times the exposure (courses with a sun; zero elsewhere), as the course's bake has it: a face turned from the sky and the ground gets it, a floor none
};

struct RtRowGpu
{
    int baseVertex;
    uint firstIndex;
    uint material;
    uint mesh;
};
KAMATA_HEAP_DECLARE_STRUCTURED(RtRowGpu);

#include "rt_probe_layout.hlsli"

struct TransformGpu
{
    row_major float4x4 world;
    row_major float4x4 previousWorld;
};
KAMATA_HEAP_DECLARE_STRUCTURED(TransformGpu);

float3 hemisphere(float3 direction)
{
    const float up = saturate(0.5 - 0.5 * direction.y + groundAndBias.w);
    return lerp(groundAndBias.xyz, skyAndLift.xyz, up);
}

float3 streamLight(ByteAddressBuffer stream, ByteAddressBuffer vertices, uint index, float3 towards)
{
    const float3 n = asfloat(vertices.Load3(index * RT_VERTEX_BYTES + 12));
    const uint side = dot(n, towards) >= 0.0 ? 0u : 1u;
    return asfloat(stream.Load3(index * RT_LIGHT_STREAM_BYTES + side * 12u));
}

// The probe's radiance along one direction.
float3 radianceAlong(RaytracingAccelerationStructure tlas, float3 origin, float3 d, out float tunnelWeight)
{
    tunnelWeight = 0.0;
    ByteAddressBuffer vertices = KAMATA_HEAP(ByteBuffer, ids.x + RT_SLOT_VERTICES);
    ByteAddressBuffer indices = KAMATA_HEAP(ByteBuffer, ids.x + RT_SLOT_INDICES);
    StructuredBuffer<RtRowGpu> rows = KAMATA_HEAP(RtRowGpu, ids.x + RT_SLOT_ROWS);
    ByteAddressBuffer stream = KAMATA_HEAP(ByteBuffer, ids.x + RT_SLOT_LIGHT);
    StructuredBuffer<float4> albedo = KAMATA_HEAP(StructFloat4, ids.x + RT_SLOT_BOUNCE_ALBEDO);
    RayDesc ray;
    ray.Origin = origin;
    ray.Direction = d;
    ray.TMin = 0.0;
    ray.TMax = params.x;
    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(tlas, 0, 0x1, ray);
    while (q.Proceed())
    {
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
            q.CommitNonOpaqueTriangleHit();
    }
    if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT)
        return hemisphere(d);
    StructuredBuffer<float> tunnelOf = KAMATA_HEAP(StructFloat, ids.x + RT_SLOT_TUNNEL);   // (the game's tunnel weight of the hit's vertices, interpolated: the probe's own measure of a tunnel)
    const RtRowGpu row = rows[q.CommittedInstanceID() + q.CommittedGeometryIndex()];
    const uint at = (row.firstIndex + q.CommittedPrimitiveIndex() * 3u) * 4u;
    const int3 index = int3(indices.Load(at), indices.Load(at + 4u), indices.Load(at + 8u)) + row.baseVertex;
    const float2 bary = q.CommittedTriangleBarycentrics();
    const float3 w = float3(1.0 - bary.x - bary.y, bary.x, bary.y);
    tunnelWeight = tunnelOf[uint(index.x)] * w.x + tunnelOf[uint(index.y)] * w.y + tunnelOf[uint(index.z)] * w.z;
    const float3 towards = -d;
    const float3 light = streamLight(stream, vertices, uint(index.x), towards) * w.x + streamLight(stream, vertices, uint(index.y), towards) * w.y + streamLight(stream, vertices, uint(index.z), towards) * w.z;
    return light * albedo[row.material].xyz;
}

groupshared float3 gRadiance[64];
groupshared float gTunnel[64];

// One group of 64 lanes a probe: lane i traces ray i (a ray's answer does not depend on the others), then lane 0 adds the radiance up in the table's order: no atomic, the same sum every run.
[numthreads(64, 1, 1)] void main_cs(uint3 group : SV_GroupID, uint lane : SV_GroupIndex)
{
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, ids.x + RT_SLOT_TLAS);
    StructuredBuffer<uint> list = KAMATA_HEAP(StructUint, ids.x + RT_SLOT_PROBE_LIST);
    StructuredBuffer<float4> table = KAMATA_HEAP(StructFloat4, ids.x + RT_SLOT_PROBE_TABLE);
    RWStructuredBuffer<RtProbeGpu> probes = KAMATA_HEAP(RwRtProbeGpu, ids.x + RT_SLOT_PROBES_UAV);
    StructuredBuffer<TransformGpu> transforms = KAMATA_HEAP(TransformGpu, ids.y);
    const uint transform = list[group.x];
    const float3 centre = transforms[transform].world[3].xyz + float3(0.0, -skyAndLift.w, 0.0);
    float tunnelWeight = 0.0;
    gRadiance[lane] = lane < ids.w ? radianceAlong(tlas, centre, table[lane * 3u].xyz, tunnelWeight) * params.y : float3(0, 0, 0);
    gTunnel[lane] = lane < ids.w ? tunnelWeight : 0.0;
    GroupMemoryBarrierWithGroupSync();
    if (lane != 0u)
        return;

    float3 cube[6];
    [unroll] for (uint f = 0; f < 6; ++f)
        cube[f] = float3(0, 0, 0);
    for (uint i = 0; i < ids.w; ++i)
    {
        const float4 w0 = table[i * 3u + 1u], w1 = table[i * 3u + 2u];
        const float3 radiance = gRadiance[i];
        cube[0] += radiance * w0.x;
        cube[1] += radiance * w0.y;
        cube[2] += radiance * w0.z;
        cube[3] += radiance * w0.w;
        cube[4] += radiance * w1.x;
        cube[5] += radiance * w1.y;
    }
    // How far inside a tunnel the probe is, from the game's own data: the mean tunnel weight of the vertices its rays hit (a miss counts 0), summed in the lanes' order. It rises over the object's positions, so a car driving
    // through a mouth changes gradually. The probe's light is multiplied by the tunnel's gain by it, and the first cube face's w carries it to the object's pixel shader (the reflection's weight).
    float tunnelSum = 0.0;
    for (uint r = 0; r < ids.w; ++r)
        tunnelSum += gTunnel[r];
    const float tunnelness = smoothstep(tunnel.x, tunnel.y, tunnelSum / float(max(ids.w, 1u)));
    const float gain = lerp(1.0, tunnel.z, tunnelness);
    RtProbeGpu probe;
    [unroll] for (uint k = 0; k < 6; ++k)
        probe.cube[k] = float4(cube[k] * gain, k == 0 ? tunnelness : 0.0);
    // The fill: (1 - n.y^2) of it is the sum over the horizontal faces of n_a^2 times the face, so the four horizontal faces hold it whole.
    probe.cube[0].xyz += fill.xyz;
    probe.cube[1].xyz += fill.xyz;
    probe.cube[4].xyz += fill.xyz;
    probe.cube[5].xyz += fill.xyz;

    // The nearest four lamps (squared distance, then index): an insertion into a sorted list of four.
    uint nearest[4] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
    float nearestD[4] = {1e30, 1e30, 1e30, 1e30};
    if (gridDim.w != 0u)
    {
        StructuredBuffer<uint> cellStart = KAMATA_HEAP(StructUint, ids.x + RT_SLOT_LAMP_CELLS);
        StructuredBuffer<uint> lampOfCell = KAMATA_HEAP(StructUint, ids.x + RT_SLOT_LAMP_INDEX);
        StructuredBuffer<float4> lampData = KAMATA_HEAP(StructFloat4, ids.x + RT_SLOT_LAMP_DATA);
        const int3 cell0 = int3(floor((centre - gridOriginAndCell.xyz) / gridOriginAndCell.w));
        for (int z = cell0.z - 1; z <= cell0.z + 1; ++z)
        {
            if (z < 0 || z >= int(gridDim.z))
                continue;
            for (int y = cell0.y - 1; y <= cell0.y + 1; ++y)
            {
                if (y < 0 || y >= int(gridDim.y))
                    continue;
                for (int x = cell0.x - 1; x <= cell0.x + 1; ++x)
                {
                    if (x < 0 || x >= int(gridDim.x))
                        continue;
                    const uint cell = uint(x) + gridDim.x * (uint(y) + gridDim.y * uint(z));
                    for (uint e = cellStart[cell]; e < cellStart[cell + 1u]; ++e)
                    {
                        const uint lamp = lampOfCell[e];
                        const float3 toLamp = lampData[lamp * 2u].xyz - centre;
                        const float d2 = dot(toLamp, toLamp);
                        if (d2 >= params.z * params.z)
                            continue;
                        // (a lamp is listed in one cell only: no duplicate to skip)
                        uint at = 4u;
                        [unroll] for (uint s = 0; s < 4; ++s)
                        {
                            if (at == 4u && (d2 < nearestD[s] || (d2 == nearestD[s] && lamp < nearest[s])))
                                at = s;
                        }
                        if (at < 4u)
                        {
                            [unroll] for (uint m = 3; m > 0; --m)
                            {
                                if (m > at)
                                {
                                    nearest[m] = nearest[m - 1u];
                                    nearestD[m] = nearestD[m - 1u];
                                }
                            }
                            nearest[at] = lamp;
                            nearestD[at] = d2;
                        }
                    }
                }
            }
        }
    }
    probe.lamps = uint4(nearest[0], nearest[1], nearest[2], nearest[3]);
    probes[transform] = probe;
}
