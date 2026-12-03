// Bindless draw: the per-draw data and the texture both come out of the
// descriptor heap by index (the heap arrays of rhi_heap.hlsli). The per-draw input
// is the draw id, set by a root constant (or by ExecuteIndirect); the other root
// constant is the heap index where the descriptor set starts.
#include "rhi/shaders/rhi_heap.hlsli"
#include "caps_layout.h"

struct DrawData {
    float x, y, w, h;  // NDC top-left corner and size
    uint tex;
    uint pad0, pad1, pad2;
};
KAMATA_HEAP_DECLARE_STRUCTURED(DrawData);

cbuffer Root : register(b0) { uint drawId; uint heapBase; };

struct VSOut {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation uint tex : TEXCOORD1;
};

VSOut main_vs(uint vid : SV_VertexID)
{
    StructuredBuffer<DrawData> dd = KAMATA_HEAP(DrawData, heapBase + CAPS_DRAWDATA_INDEX);
    DrawData d = dd[drawId];
    float2 c = float2(vid & 1u, vid >> 1);  // corner 0..1 from the index value
    VSOut o;
    o.pos = float4(d.x + c.x * d.w, d.y - c.y * d.h, 0.0, 1.0);
    o.uv = c;
    o.tex = d.tex;
    return o;
}

float4 main_ps(VSOut i) : SV_Target
{
    Texture2D<float4> t = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(heapBase + i.tex));
    int2 p = min(int2(i.uv * CAPS_IND_TEX_SIZE), int2(CAPS_IND_TEX_SIZE - 1, CAPS_IND_TEX_SIZE - 1));
    return t.Load(int3(p, 0));
}
