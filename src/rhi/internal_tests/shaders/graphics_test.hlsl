// The shaders of rhi_metal_graphics_gpu (K13 phase 2, slice B2): what a draw reads and writes through the binding model of rhi/gpu.h, on the platform's backend. The layouts are in
// internal_tests/metal_graphics_gpu_test.cpp.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"

// The graphics layout's root: b0 (the heap base of the test's descriptor set, a mode, two floats and a colour: 8 words) and a root SRV t0 (the pixel shader's).
cbuffer Constants : register(b0)
{
    uint gBase;
    uint gMode;
    float gScale;
    float gUnused;
    float4 gColor;
};
ByteAddressBuffer gRootIn : register(t0);

struct VsOut
{
    float4 pos : SV_Position;
    float4 color : COLOR0;
};

// A position and a vertex colour (Float3 and Unorm8x4).
VsOut vs_color(float3 pos : POSITION, float4 color : COLOR0)
{
    VsOut o;
    o.pos = float4(pos, 1.0f);
    o.color = color;
    return o;
}

float4 ps_color(VsOut i) : SV_Target0
{
    return i.color;
}

// The constants as a colour: red and green from the colour, blue from the heap base word (so that a constant written to the wrong kind of layout shows).
float4 ps_const(VsOut i) : SV_Target0
{
    return float4(gColor.r, gColor.g, float(gBase) / 255.0f, 1.0f);
}

// Instancing: a per-instance offset (TEXCOORD1, a Float2 of its own vertex buffer) moves the triangle; SV_InstanceID (without the first instance) is the red channel.
struct InstOut
{
    float4 pos : SV_Position;
    nointerpolation uint instance : INSTANCE;
};

InstOut vs_instance(float3 pos : POSITION, float2 offset : TEXCOORD1, uint instance : SV_InstanceID)
{
    InstOut o;
    o.pos = float4(pos.xy + offset, pos.z, 1.0f);
    o.instance = instance;
    return o;
}

float4 ps_instance(InstOut i) : SV_Target0
{
    return float4(float(i.instance + 1u) * 0.25f, 0.0f, 0.0f, 1.0f);
}

// No vertex buffer: six corners of two triangles (left and right half) from SV_VertexID, red = the vertex id / 8.
VsOut vs_vertex_id(uint vid : SV_VertexID)
{
    static const float2 corners[6] = {float2(-0.9f, -0.9f), float2(-0.1f, -0.9f), float2(-0.5f, 0.9f), float2(0.1f, -0.9f), float2(0.9f, -0.9f), float2(0.5f, 0.9f)};
    VsOut o;
    o.pos = float4(corners[vid % 6u], 0.5f, 1.0f);
    o.color = float4(float(vid) / 8.0f, 0.0f, 0.0f, 1.0f);
    return o;
}

// Two colour targets of different formats: the colour, and a float that is a function of it.
struct MrtOut
{
    float4 c0 : SV_Target0;
    float c1 : SV_Target1;
};

MrtOut ps_mrt(VsOut i)
{
    MrtOut o;
    o.c0 = i.color;
    o.c1 = i.color.r * 2.0f + 0.5f;
    return o;
}

// A texture and a buffer of the heap, a static sampler, and a root buffer: out = sample(texture at the pixel / 2) * tint (heap buffer, 4 uints in 0..255) + the root buffer's
// first word as a float added to blue. The descriptor set's base index is gBase, the texture is entry 0 and the buffer entry 1.
float4 ps_heap(VsOut i) : SV_Target0
{
    Texture2D<float4> tex = KAMATA_HEAP(Tex2DFloat4, gBase + 0u);
    StructuredBuffer<uint> tint = KAMATA_HEAP(StructUint, gBase + 1u);
    const float2 uv = i.pos.xy / 8.0f;
    float4 c = tex.SampleLevel(gPointClamp, uv, 0.0f);
    c *= float4(tint[0], tint[1], tint[2], tint[3]) / 255.0f;
    c.b += asfloat(gRootIn.Load(0));
    return c;
}

// A pixel shader with an output and a pass with no colour target: the output is dropped.
float4 ps_depth_only(VsOut i) : SV_Target0
{
    return float4(1.0f, 1.0f, 1.0f, 1.0f);
}

// ---- compute: what a pass drew, and a depth texture, to a buffer -----------------------------------------------------------------------------------------------------------

// The 8 x 8 RGBA8 texel (x, y) of heap entry 0, packed into a uint (red in the low byte), to the RW structured buffer of entry 1.
[numthreads(8, 8, 1)]
void cs_pack(uint3 id : SV_DispatchThreadID)
{
    Texture2D<float4> src = KAMATA_HEAP(Tex2DFloat4, gBase + 0u);
    RWStructuredBuffer<uint> dst = KAMATA_HEAP(RwStructUint, gBase + 1u);
    const uint4 c = uint4(round(saturate(src.Load(int3(id.xy, 0))) * 255.0f));
    dst[id.y * 8u + id.x] = c.x | (c.y << 8) | (c.z << 16) | (c.w << 24);
}

// The bits of the 8 x 8 depth texture of heap entry 0 to the RW structured buffer of entry 1.
[numthreads(8, 8, 1)]
void cs_depth(uint3 id : SV_DispatchThreadID)
{
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, gBase + 0u);
    RWStructuredBuffer<uint> dst = KAMATA_HEAP(RwStructUint, gBase + 1u);
    dst[id.y * 8u + id.x] = asuint(depth.Load(int3(id.xy, 0)));
}

// ---- order between encoders (slice B3) -----------------------------------------------------------------------------------------------------------------------------------

// A slow producer: the RW structured buffer of heap entry 0 gets, at index id.x, the result of 500000 steps of a linear congruential generator seeded with id.x + gMode (the CPU
// computes the same). The loop is long so that a consumer that is not ordered after it reads the old value.
[numthreads(64, 1, 1)]
void cs_fill(uint3 id : SV_DispatchThreadID)
{
    RWStructuredBuffer<uint> dst = KAMATA_HEAP(RwStructUint, gBase + 0u);
    uint v = id.x + gMode;
    for (uint i = 0u; i < 500000u; ++i)
        v = v * 1664525u + 1013904223u;
    dst[id.x] = v;
}

// A consumer: the first word of the structured buffer of heap entry 0 as a colour (the bytes of the word, red in the low byte).
float4 ps_read(VsOut i) : SV_Target0
{
    StructuredBuffer<uint> src = KAMATA_HEAP(StructUint, gBase + 0u);
    const uint v = src[0];
    return float4(float(v & 255u), float((v >> 8) & 255u), float((v >> 16) & 255u), float(v >> 24)) / 255.0f;
}

// A consumer of a texture: the texel under the pixel, of the 2D texture of heap entry 0.
float4 ps_texel(VsOut i) : SV_Target0
{
    Texture2D<float4> src = KAMATA_HEAP(Tex2DFloat4, gBase + 0u);
    return src.Load(int3(int2(i.pos.xy), 0));
}
