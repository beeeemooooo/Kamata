// RT lighting L2a: the load-time bake of the course's light (KAMATA'S ADDITION, not the game's: src/render/frontend/rt_lighting_values.h, docs/status/rt/l2a.md). One thread per vertex of the scene's shared vertex buffer
// (the course's meshes come first in it; a vertex with a zero normal is not a lit course vertex), two sides each: the side the stored normal points to and the opposite one (the course's strips alternate their winding, so
// neither is "the front"; the course pipeline's vertex shader picks the side facing the camera). For a side with normal n:
//   sun    the game's own light (direction and colour as the load chose them) times n.L, with one shadow ray against the COURSE (instance mask 0x1: the frame's sun pass already darkens a pixel under a prop, a scenery
//          object or a car, so those are not traced here: a pixel would be darkened twice);
//   sky    `samples` cosine-weighted rays against the course; each ray that escapes adds the hemisphere's colour in its direction (the ground colour below the horizon, the sky's average above, a smooth mix between), so
//          the term is the ambient light times the side's visibility;
//   lamps  every street lamp of the grid's 27 cells around the vertex within its range: colour x (1 - d / range)^2 x n.L, one visibility ray against the course that stops `clearance` short of the lamp's head.
// No bounce and no emissive surface (L2b). The light is multiplied by the exposure; where it is below `fallbackLight` (a tunnel: no lamp position, no sky) it blends smoothly towards the game's own vertex colour times
// a factor, so that the texture comes out as the game painted it for the dark.
// Deterministic: the rays' directions are a hash of (vertex index, side, sample); the loops run in a fixed order; there is no atomic.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rt_layout.h"

cbuffer Root : register(b0)
{
    uint4 ids;            // x: the ray-tracing set (the structure and the scene's vertices), y: the bake's own set, z: the vertices to bake, w: the sun is on (1)
    float4 sunAndExposure;     // xyz: unit, towards the sun; w: exposure
    float4 sunColourAndBias;   // xyz: the sun's colour; w: a ray starts this far off the vertex along the side's normal
    float4 skyAndLength;       // xyz: the sky's colour; w: how far the sun's and the sky's rays look
    float4 groundAndRange;     // xyz: the ground's colour; w: a lamp's range
    float4 lampParams;         // x: the clearance short of a lamp, y: the least n.L, z: the fallback's light level, w: the fallback's factor of the game's colour
    float4 gridOriginAndCell;  // xyz: the lamp grid's origin; w: a cell's width
    uint4 gridDim;             // xyz: cells along each axis; w: the lamps
    uint4 samples;             // x: the sky rays per side
    float4 bounceParams;       // x: the bounce's strength, y: the hemisphere's horizon bias
    float4 fillColour;         // xyz: the vertical-face fill (courses with a sun only), w: the share of the game's vertex colour kept as a multiplier (0: none)
    float4 emitOriginAndCell;  // the emitters' grid (the tunnels' light strips, as triangles): origin and cell
    uint4 emitDim;             // xyz: cells along each axis; w: the emitters
    float4 emitParams;         // x: the emitters' range, y: the clearance short of the sampled point
};

struct RtRowGpu
{
    int baseVertex;
    uint firstIndex;
    uint material;
    uint mesh;
};
KAMATA_HEAP_DECLARE_STRUCTURED(RtRowGpu);

static const float kPi = 3.14159265;

uint pcg(uint v)
{
    const uint s = v * 747796405u + 2891336453u;
    const uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}

float2 random2(uint vertex, uint side, uint sampleIndex)
{
    uint h = pcg(vertex * 8u + side);   // (side is 0 or 1 for the sun, the sky and the lamps, 2 and 3 for the bounce, 4 and 5 for the emitters: eight streams a vertex)
    h = pcg(h ^ (sampleIndex * 0x9E3779B9u));
    const uint h2 = pcg(h + 0x68E31DA4u);
    return float2(float(h >> 8), float(h2 >> 8)) * (1.0 / 16777216.0);
}

// An orthonormal basis around a unit normal (Duff et al.).
void basisOf(float3 n, out float3 t, out float3 b)
{
    const float s = n.z >= 0.0 ? 1.0 : -1.0;
    const float a = -1.0 / (s + n.z);
    const float c = n.x * n.y * a;
    t = float3(1.0 + s * n.x * n.x * a, s * c, -s * n.x);
    b = float3(c, s + n.y * n.y * a, -n.y);
}

bool blocked(RaytracingAccelerationStructure tlas, float3 origin, float3 direction, float length_)
{
    RayDesc ray;
    ray.Origin = origin;
    ray.Direction = direction;
    ray.TMin = 0.0;
    ray.TMax = length_;
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(tlas, 0, 0x1, ray);   // the course only
    while (q.Proceed())
    {
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
            q.CommitNonOpaqueTriangleHit();
    }
    return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
}

// The hemisphere's colour in a direction: the world's up is -y (y is down); the ground below the horizon, the sky above, mixed by how far up the direction points.
float3 hemisphere(float3 direction)
{
    const float up = saturate(0.5 - 0.5 * direction.y + bounceParams.y);   // (the bias lifts the horizon towards the sky: a vertical face is not starved)
    return lerp(groundAndRange.xyz, skyAndLength.xyz, up);
}

float3 lightOfSide(RaytracingAccelerationStructure tlas, float3 p, float3 n, uint vertex, uint side)
{
    const float3 origin = p + n * sunColourAndBias.w;
    float3 sum = float3(0, 0, 0);
    // The sun.
    if (ids.w != 0u)
    {
        const float ndl = dot(n, sunAndExposure.xyz);
        if (ndl > 0.0 && !blocked(tlas, origin, sunAndExposure.xyz, skyAndLength.w))
            sum += sunColourAndBias.xyz * ndl;
    }
    // The sky: cosine-weighted rays, each that escapes adds the hemisphere's colour in its direction.
    float3 t, b;
    basisOf(n, t, b);
    float3 ambient = float3(0, 0, 0);
    for (uint i = 0u; i < samples.x; ++i)
    {
        const float2 u = random2(vertex, side, i);
        const float r = sqrt(u.x);
        const float phi = 2.0 * kPi * u.y;
        const float3 d = normalize(t * (r * cos(phi)) + b * (r * sin(phi)) + n * sqrt(max(1.0 - u.x, 0.0)));
        if (!blocked(tlas, origin, d, skyAndLength.w))
            ambient += hemisphere(d);
    }
    sum += ambient / float(max(samples.x, 1u));
    // The street lamps of the 27 cells around the vertex.
    if (gridDim.w != 0u)
    {
        StructuredBuffer<uint> cellStart = KAMATA_HEAP(StructUint, ids.y + RT_BAKE_SLOT_CELL_START);
        StructuredBuffer<uint> lampOfCell = KAMATA_HEAP(StructUint, ids.y + RT_BAKE_SLOT_LAMP_OF_CELL);
        StructuredBuffer<float4> lampData = KAMATA_HEAP(StructFloat4, ids.y + RT_BAKE_SLOT_LAMP_DATA);   // two per lamp: the position, the colour
        const int3 centre = int3(floor((p - gridOriginAndCell.xyz) / gridOriginAndCell.w));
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
                        const float3 position = lampData[lamp * 2u].xyz;
                        const float3 colour = lampData[lamp * 2u + 1u].xyz;
                        const float3 toLamp = position - p;
                        const float d = length(toLamp);
                        if (d >= groundAndRange.w || d < 1e-3)
                            continue;
                        const float3 unit = toLamp / d;
                        const float facing = dot(n, unit);
                        if (facing <= lampParams.y)
                            continue;
                        const float length_ = max(d - lampParams.x, 0.0);
                        if (length_ > 0.0 && blocked(tlas, origin, unit, length_))
                            continue;
                        float reach = saturate(1.0 - d / groundAndRange.w);
                        reach *= reach;
                        sum += colour * (reach * facing);
                    }
                }
            }
        }
    }
    // The tunnels' light strips: each triangle of the 27 cells around the vertex is an emitter, sampled at a point of it that is a hash of (vertex, side, emitter): reach x n.L x its colour, one visibility ray.
    if (emitDim.w != 0u)
    {
        StructuredBuffer<uint> eCellStart = KAMATA_HEAP(StructUint, ids.y + RT_BAKE_SLOT_EMIT_CELLS);
        StructuredBuffer<uint> eOfCell = KAMATA_HEAP(StructUint, ids.y + RT_BAKE_SLOT_EMIT_OF_CELL);
        StructuredBuffer<float4> eData = KAMATA_HEAP(StructFloat4, ids.y + RT_BAKE_SLOT_EMIT_DATA);   // four per emitter: the corners, the colour
        const int3 centre = int3(floor((p - emitOriginAndCell.xyz) / emitOriginAndCell.w));
        for (int z = centre.z - 1; z <= centre.z + 1; ++z)
        {
            if (z < 0 || z >= int(emitDim.z))
                continue;
            for (int y = centre.y - 1; y <= centre.y + 1; ++y)
            {
                if (y < 0 || y >= int(emitDim.y))
                    continue;
                for (int x = centre.x - 1; x <= centre.x + 1; ++x)
                {
                    if (x < 0 || x >= int(emitDim.x))
                        continue;
                    const uint cell = uint(x) + emitDim.x * (uint(y) + emitDim.y * uint(z));
                    for (uint e = eCellStart[cell]; e < eCellStart[cell + 1u]; ++e)
                    {
                        const uint slot = eOfCell[e];
                        const float2 u = random2(vertex, side + 4u, slot);
                        const float su = sqrt(u.x);
                        const float3 q = eData[slot * 4u].xyz * (1.0 - su) + eData[slot * 4u + 1u].xyz * (su * (1.0 - u.y)) + eData[slot * 4u + 2u].xyz * (su * u.y);
                        const float3 toPoint = q - p;
                        const float d = length(toPoint);
                        if (d >= emitParams.x || d < 1e-3)
                            continue;
                        const float3 unit = toPoint / d;
                        const float facing = dot(n, unit);
                        if (facing <= lampParams.y)
                            continue;
                        const float length_ = max(d - emitParams.y, 0.0);
                        if (length_ > 0.0 && blocked(tlas, origin, unit, length_))
                            continue;
                        float reach = saturate(1.0 - d / emitParams.x);
                        reach *= reach;
                        sum += eData[slot * 4u + 3u].xyz * (reach * facing);
                    }
                }
            }
        }
    }
    return sum;
}

float3 withFallback(float3 light, float3 bounce, float3 gameColour, float open)
{
    const float lum = dot(light, float3(0.2126, 0.7152, 0.0722));
    const float w = smoothstep(0.0, max(lampParams.z, 1e-6), lum) * open;   // (an enclosed side, a tunnel's, takes the game's own colour whatever light the mouth's sky sends in)   // (the weight is of the traced light alone: the bounce must not hide a tunnel's darkness)
    return lerp(gameColour * lampParams.w, light + bounce, w);
}

// Pass 1: the sun, the sky and the lamps of each side, exposed, into the first stream (slot 4); nothing of the fallback yet.
[numthreads(64, 1, 1)] void main_cs(uint3 id : SV_DispatchThreadID)
{
    const uint vertex = id.x;
    if (vertex >= ids.z)
        return;
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, ids.x + RT_SLOT_TLAS);
    ByteAddressBuffer vertices = KAMATA_HEAP(ByteBuffer, ids.x + RT_SLOT_VERTICES);
    RWByteAddressBuffer first = KAMATA_HEAP(RwByteBuffer, ids.y + RT_BAKE_SLOT_FIRST);
    const uint at = vertex * RT_VERTEX_BYTES;
    const float3 p = asfloat(vertices.Load3(at));
    const float3 n = asfloat(vertices.Load3(at + 12));
    float3 front = float3(0, 0, 0), back = float3(0, 0, 0);
    if (dot(n, n) > 0.25)   // (a vertex of no lit surface, or of a billboard, has none)
    {
        const float3 unit = normalize(n);
        front = lightOfSide(tlas, p, unit, vertex, 0u) * sunAndExposure.w;
        back = lightOfSide(tlas, p, -unit, vertex, 1u) * sunAndExposure.w;
    }
    first.Store3(vertex * RT_LIGHT_STREAM_BYTES, asuint(front));
    first.Store3(vertex * RT_LIGHT_STREAM_BYTES + 12u, asuint(back));
}

// The first pass's light at a vertex of the course, the side that faces `towards` (the direction to the viewer of that surface point).
float3 firstLightAt(ByteAddressBuffer vertices, RWByteAddressBuffer first, uint index, float3 towards)
{
    const float3 n = asfloat(vertices.Load3(index * RT_VERTEX_BYTES + 12));
    const uint side = dot(n, towards) >= 0.0 ? 0u : 1u;
    return asfloat(first.Load3(index * RT_LIGHT_STREAM_BYTES + side * 12u));
}

// One bounce: cosine-weighted rays; a ray that hits the course brings back the hit's first-pass light (interpolated over the triangle) times the hit material's albedo.
float3 bounceOfSide(RaytracingAccelerationStructure tlas, float3 p, float3 n, uint vertex, uint side)
{
    ByteAddressBuffer vertices = KAMATA_HEAP(ByteBuffer, ids.x + RT_SLOT_VERTICES);
    ByteAddressBuffer indices = KAMATA_HEAP(ByteBuffer, ids.x + RT_SLOT_INDICES);
    StructuredBuffer<RtRowGpu> rows = KAMATA_HEAP(RtRowGpu, ids.x + RT_SLOT_ROWS);
    RWByteAddressBuffer first = KAMATA_HEAP(RwByteBuffer, ids.y + RT_BAKE_SLOT_FIRST);
    StructuredBuffer<float4> albedo = KAMATA_HEAP(StructFloat4, ids.y + RT_BAKE_SLOT_ALBEDO);
    const float3 origin = p + n * sunColourAndBias.w;
    float3 t, b;
    basisOf(n, t, b);
    float3 sum = float3(0, 0, 0);
    for (uint i = 0u; i < samples.y; ++i)
    {
        const float2 u = random2(vertex, side + 2u, i);
        const float r = sqrt(u.x);
        const float phi = 2.0 * kPi * u.y;
        const float3 d = normalize(t * (r * cos(phi)) + b * (r * sin(phi)) + n * sqrt(max(1.0 - u.x, 0.0)));
        RayDesc ray;
        ray.Origin = origin;
        ray.Direction = d;
        ray.TMin = 0.0;
        ray.TMax = skyAndLength.w;
        RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
        q.TraceRayInline(tlas, 0, 0x1, ray);
        while (q.Proceed())
        {
            if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
                q.CommitNonOpaqueTriangleHit();
        }
        if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT)
            continue;
        const RtRowGpu row = rows[q.CommittedInstanceID() + q.CommittedGeometryIndex()];
        const uint at = (row.firstIndex + q.CommittedPrimitiveIndex() * 3u) * 4u;
        const int3 index = int3(indices.Load(at), indices.Load(at + 4u), indices.Load(at + 8u)) + row.baseVertex;
        const float2 bary = q.CommittedTriangleBarycentrics();
        const float3 w = float3(1.0 - bary.x - bary.y, bary.x, bary.y);
        const float3 towards = -d;
        const float3 light = firstLightAt(vertices, first, uint(index.x), towards) * w.x + firstLightAt(vertices, first, uint(index.y), towards) * w.y + firstLightAt(vertices, first, uint(index.z), towards) * w.z;
        sum += light * albedo[row.material].xyz;
    }
    return sum / float(max(samples.y, 1u)) * bounceParams.x;
}

// Pass 2: the bounce, then the final light of each side (with the fallback), into the stream the course pipeline reads (slot 3).
[numthreads(64, 1, 1)] void main_bounce_cs(uint3 id : SV_DispatchThreadID)
{
    const uint vertex = id.x;
    if (vertex >= ids.z)
        return;
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, ids.x + RT_SLOT_TLAS);
    ByteAddressBuffer vertices = KAMATA_HEAP(ByteBuffer, ids.x + RT_SLOT_VERTICES);
    RWByteAddressBuffer first = KAMATA_HEAP(RwByteBuffer, ids.y + RT_BAKE_SLOT_FIRST);
    RWByteAddressBuffer output = KAMATA_HEAP(RwByteBuffer, ids.y + RT_BAKE_SLOT_OUTPUT);
    const uint at = vertex * RT_VERTEX_BYTES;
    const float3 p = asfloat(vertices.Load3(at));
    const float3 n = asfloat(vertices.Load3(at + 12));
    const float3 gameColour = asfloat(vertices.Load3(at + 24));
    const float3 lightFront = asfloat(first.Load3(vertex * RT_LIGHT_STREAM_BYTES));
    const float3 lightBack = asfloat(first.Load3(vertex * RT_LIGHT_STREAM_BYTES + 12u));
    float3 bounceFront = float3(0, 0, 0), bounceBack = float3(0, 0, 0);
    float openFront = 1.0, openBack = 1.0;
    if (dot(n, n) > 0.25)
    {
        const float3 unit = normalize(n);
        const float3 fill = ids.w != 0u ? fillColour.xyz * (1.0 - unit.y * unit.y) * sunAndExposure.w : float3(0, 0, 0);   // (L2c: the vertical-face fill: a face turned from the sky and the ground gets it, a floor or a ceiling none)
        bounceFront = bounceOfSide(tlas, p, unit, vertex, 0u);   // (the first pass's light the hit brings back is already exposed)
        bounceBack = bounceOfSide(tlas, p, -unit, vertex, 1u);
        if (ids.w != 0u)   // a course with a sun: its tunnels' light is the game's; a lit course's lamps are traced
        {
            StructuredBuffer<float> tunnelOf = KAMATA_HEAP(StructFloat, ids.y + RT_BAKE_SLOT_TUNNEL);
            openFront = openBack = 1.0 - tunnelOf[vertex];   // (the game's tunnel weight of the vertex: the fill and the traced light give way to the game's own colour)
        }
        bounceFront += fill * openFront;   // (the fill is a sky's: a side no sky reaches does not get it)
        bounceBack += fill * openBack;
    }
    // The variant (L2c): a share of the game's own colour as an occlusion-like multiplier on courses with a sun (the game's baked shade); 0 is off.
    const float3 keep = ids.w != 0u ? lerp(float3(1, 1, 1), min(gameColour, 1.5), fillColour.w) : float3(1, 1, 1);
    output.Store3(vertex * RT_LIGHT_STREAM_BYTES, asuint(withFallback(lightFront, bounceFront, gameColour, openFront) * keep));
    output.Store3(vertex * RT_LIGHT_STREAM_BYTES + 12u, asuint(withFallback(lightBack, bounceBack, gameColour, openBack) * keep));
}
