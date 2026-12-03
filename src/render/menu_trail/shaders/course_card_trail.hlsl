// The course card's trail (docs/status/k8/u6-course-card-trail.md; `0x27E0B8`): a buffer's tint and its triangles.
// `tint_ps` is the tint sprite `0x259D98(colour, 1)` over the whole buffer in whole bytes, as the GS blends: `Cd + ((Cs - Cd) * As >> 7)`, the shift arithmetic (a negative difference rounds down; the trail's
// feedback settles where the rounding lets it, the reasoning of rule D505). It reads the pair's last buffer and writes the other; nothing is blended by the pipeline, and the alpha written is 1.
// `triangle_*` draws the tick's triangles over it, one instance per triangle, alpha blended by the pipeline in float (the colour only: the alpha stays 1); B's pipeline also tests the GS z (GEQUAL) and writes it.
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/menu_trail/menu_trail_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gSource;       // the descriptor set entry of the buffer the tint reads
    uint gTint;         // red | green << 8 | blue << 16 | alpha << 24 (alpha over 0x80)
    uint gFirst;        // the first triangle of the draw
    float gScale;       // buffer pixels per game screen pixel
    float gWidth;       // the buffer's size in pixels
    float gHeight;
    float gPad;
};

struct GpuTrailCorner {
    float4 position;    // x, y, depth, spare
    float4 colour;
};
StructuredBuffer<GpuTrailCorner> gCorners : register(t0);

float4 tint_vs(uint id : SV_VertexID) : SV_Position
{
    const float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}

float4 tint_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> before = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + gSource));
    const int3 colour = int3(floor(before.Load(int3(int2(position.xy), 0)).rgb * 255.0 + 0.5));
    const int3 tint = int3(gTint & 0xFF, (gTint >> 8) & 0xFF, (gTint >> 16) & 0xFF);
    const int weight = int(gTint >> 24);
    const int3 blended = clamp(colour + (((tint - colour) * weight) >> TRAIL_ALPHA_SHIFT), 0, 255);
    return float4(float3(blended) / 255.0, 1.0);
}

struct TriangleOut {
    float4 position : SV_Position;
    float4 colour : COLOR0;
};

TriangleOut triangle_vs(uint vertex : SV_VertexID, uint instance : SV_InstanceID)
{
    const GpuTrailCorner c = gCorners[(gFirst + instance) * 3 + vertex];
    const float2 pixel = c.position.xy * gScale;
    TriangleOut o;
    o.position = float4(pixel.x / gWidth * 2.0 - 1.0, 1.0 - pixel.y / gHeight * 2.0, c.position.z, 1.0);
    o.colour = c.colour;
    return o;
}

float4 triangle_ps(TriangleOut i) : SV_Target0
{
    return i.colour;
}
