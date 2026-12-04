// The capability smoke test's renderer-shaped draw: instanced quads into two colour targets with a depth test, a texture reached
// by heap index and sampled through the static sampler set at a chosen mip. The root constants say where the descriptor set
// starts in the heap, which instance data and texture to read, and the mip to sample.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "caps_layout.h"

struct InstanceData {
    float x, y, w, h;   // NDC top-left corner and size
    float z;            // depth of the quad (reversed-Z: larger is nearer)
    uint tex;           // texture entry of the set
    uint pad0, pad1;
};
KAMATA_HEAP_DECLARE_STRUCTURED(InstanceData);

cbuffer Root : register(b0) {
    uint heapBase;
    uint mip;
};

struct VSOut {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation uint tex : TEXCOORD1;
    nointerpolation float4 tint : COLOR;
};

// `tint` is a per-instance vertex attribute (four bytes as unorm): the colour is multiplied by it.
VSOut main_vs(uint vid : SV_VertexID, uint inst : SV_InstanceID, float4 tint : COLOR)
{
    StructuredBuffer<InstanceData> data = KAMATA_HEAP(InstanceData, heapBase + CAPS_INSTANCE_INDEX);
    InstanceData d = data[inst];
    float2 c = float2(vid & 1u, vid >> 1);  // corner 0..1 from the index value
    VSOut o;
    o.pos = float4(d.x + c.x * d.w, d.y - c.y * d.h, d.z, 1.0);
    o.uv = c;
    o.tex = d.tex;
    o.tint = tint;
    return o;
}

struct PSOut {
    float4 color : SV_Target0;
    float2 vector : SV_Target1;
};

PSOut main_ps(VSOut i)
{
    Texture2D<float4> t = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(heapBase + i.tex));   // per instance: one wave of pixels can cover several instances
    PSOut o;
    o.color = t.SampleLevel(gPointClamp, float2(0.5, 0.5), mip) * i.tint;
    o.vector = float2(0.25, -0.5);
    return o;
}
