// RT LIGHTING L4 (docs/status/rt/l4.md): the light that changes every frame, added to the baked or probed light AFTER the scene's pass, from the light the scene's pass stored (KAMATA'S, not the game's:
// src/render/frontend/rt_lighting_values.h, "the cars' lights"). The scene's pixel shaders multiply the albedo by a light L and store L in the scene pass's fourth target (the course's baked light, an object's probe, sun and
// lamps, before the class factor). This full-screen pass finds, for each such pixel, D = the cars' lights (rtCarLights: the strongest few, one shadow ray each) minus the street lamps that an object shades (rtLampShadowLoss),
// and multiplies the picture by max(L + D, 0) / L: the pixel is albedo x (L + D), whatever the albedo and its class factor were (they cancel). A pixel whose L is zero (the sky, a decal, a billboard, a glow's own
// colour where nothing stored) is untouched. The ratio scales the fog's part of a pixel too: the cars' lights reach 2800 units at most, well inside the fog.
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/raytrace/rt_layout.h"
#include "render/raytrace/shaders/rt_dynamic_light.hlsli"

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
    float4 cameraAndBias; // xyz: the camera; w: unused
    float4 limits;      // x: the planarity tolerance (relative second difference of an axis's three pixels), y: the largest factor
    uint4 counts;       // x: the cars' lights in the list, y: the lamps of the grid, z: the light target's heap index
    float4 gridOriginCell;
    uint4 gridDim;
};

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

Out main_ps(float4 position : SV_Position)
{
    Out untouched;
    untouched.colour = float4(1.0, 1.0, 1.0, 1.0);
    untouched.reactive = 0.0;
    const int2 pixel = int2(position.xy);
    Texture2D<float4> lightTarget = KAMATA_HEAP(Tex2DFloat4, counts.z);
    const float3 stored = lightTarget.Load(int3(pixel, 0)).rgb;
    const float lightMax = max(stored.r, max(stored.g, stored.b));
    if (lightMax <= 1e-4)
        return untouched;   // the sky, a decal, anything that stored no light
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, depthIndex);
    float d0, dx0, dx1, dy0, dy1;
    const float3 p = worldAt(depth, pixel, d0);
    if (d0 <= 0.0)
        return untouched;
    if (pixel.x < 1 || pixel.y < 1 || pixel.x >= int(width) - 1 || pixel.y >= int(height) - 1)
        return untouched;
    // As the sun pass: central differences, and only where each axis's three pixels lie on one plane.
    const float3 px0 = worldAt(depth, pixel + int2(-1, 0), dx0), px1 = worldAt(depth, pixel + int2(1, 0), dx1);
    const float3 py0 = worldAt(depth, pixel + int2(0, -1), dy0), py1 = worldAt(depth, pixel + int2(0, 1), dy1);
    const float3 ax0 = p - px0, ax1 = px1 - p, ay0 = p - py0, ay1 = py1 - p;
    if (length(ax1 - ax0) > limits.x * max(length(ax0), length(ax1)) || length(ay1 - ay0) > limits.x * max(length(ay0), length(ay1)))
        return untouched;
    const float3 toCamera = cameraAndBias.xyz - p;
    const float distanceToCamera = length(toCamera);
    float3 n = cross(px1 - px0, py1 - py0);
    const float nLength = length(n);
    if (nLength < 1e-12)
        return untouched;
    n /= nLength;
    if (dot(n, toCamera) < 0.0)
        n = -n;
    float3 delta = float3(0.0, 0.0, 0.0);
    if (counts.y != 0u)
        delta -= rtLampShadowLoss(heapBase, gridOriginCell, gridDim, p, n, n, distanceToCamera);
    if (counts.x != 0u)
        delta += rtCarLights(heapBase, counts.x, p, n, n, distanceToCamera);
    if (dot(delta, delta) == 0.0)
        return untouched;
    const float3 factor = min(max(stored + delta, 0.0) / max(stored, 1e-4), limits.y);
    Out o;
    o.colour = float4(factor, 1.0);
    o.reactive = 1.0;
    return o;
}
