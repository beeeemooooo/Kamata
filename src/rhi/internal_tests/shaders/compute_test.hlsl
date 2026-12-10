// The compute shaders of rhi_metal_compute_gpu (K13 phase 2, slice B1): what a compute pass reads and writes through the binding model of rhi/gpu.h, on the platform's
// backend. The layouts are in internal_tests/metal_compute_gpu_test.cpp.
#include "rhi/shaders/rhi_heap.hlsli"

// Root parameters, all in register space 0: the constants b0 (the heap base and two words), a root SRV t0 and a root UAV u0.
cbuffer Constants : register(b0)
{
    uint gBase;   // the heap index of the test's descriptor set
    uint gScale;
    uint gOffset;
};
ByteAddressBuffer gRootIn : register(t0);
RWByteAddressBuffer gRootOut : register(u0);

// 16 x 8 invocations: out[i] = in[i] * scale + offset (heap structured buffers), the texel (x, y) = (i, in[i], scale, offset), and the root UAV gets the root SRV's
// word i xor i.
[numthreads(8, 8, 1)]
void main_bindings(uint3 id : SV_DispatchThreadID)
{
    const uint i = id.y * 16u + id.x;
    StructuredBuffer<uint> input = KAMATA_HEAP(StructUint, gBase + 0u);
    RWStructuredBuffer<uint> output = KAMATA_HEAP(RwStructUint, gBase + 1u);
    RWTexture2D<float4> image = KAMATA_HEAP(RwTex2DFloat4, gBase + 2u);
    const uint v = input[i];
    output[i] = v * gScale + gOffset;
    image[id.xy] = float4(float(i), float(v), float(gScale), float(gOffset));
    gRootOut.Store(i * 4u, gRootIn.Load(i * 4u) ^ i);
}

// A depth texture read through the heap as Texture2D<float> (a depth view reads as a float texture), its bits to a buffer.
[numthreads(8, 8, 1)]
void main_depth(uint3 id : SV_DispatchThreadID)
{
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, gBase + 0u);
    RWStructuredBuffer<uint> output = KAMATA_HEAP(RwStructUint, gBase + 1u);
    output[id.y * 16u + id.x] = asuint(depth.Load(int3(id.xy, 0)));
}

// out[i] = a * b + c on the bits of three heap buffers. Baked with -Gis (no fused multiply-add, no reordering), as the skin shader is: the result must be the CPU's
// multiply and add as two roundings.
[numthreads(8, 1, 1)]
void main_mad(uint3 id : SV_DispatchThreadID)
{
    StructuredBuffer<uint> a = KAMATA_HEAP(StructUint, gBase + 0u);
    StructuredBuffer<uint> b = KAMATA_HEAP(StructUint, gBase + 1u);
    StructuredBuffer<uint> c = KAMATA_HEAP(StructUint, gBase + 2u);
    RWStructuredBuffer<uint> output = KAMATA_HEAP(RwStructUint, gBase + 3u);
    const uint i = id.x;
    output[i] = asuint(asfloat(a[i]) * asfloat(b[i]) + asfloat(c[i]));
}

// A null texture entry and a null buffer entry read zero, and so does a read past the end of a view: out[i] = bits(texel.x) + in[i] + in[1100 + i] + guarded[8 + i], where the
// texture and `in` are null entries (`in` is a view of 8 KiB over the 4 KiB null buffer: the read at 1100 * 4 bytes is past it) and `guarded` is a view of 4 words over a
// buffer that holds 0xABABABAB everywhere (8 + i is past the view, not past the buffer).
[numthreads(8, 8, 1)]
void main_null(uint3 id : SV_DispatchThreadID)
{
    Texture2D<float4> image = KAMATA_HEAP(Tex2DFloat4, gBase + 0u);
    StructuredBuffer<uint> input = KAMATA_HEAP(StructUint, gBase + 1u);
    RWStructuredBuffer<uint> output = KAMATA_HEAP(RwStructUint, gBase + 2u);
    StructuredBuffer<uint> guarded = KAMATA_HEAP(StructUint, gBase + 3u);
    const uint i = id.y * 16u + id.x;
    output[i] = asuint(image.Load(int3(id.xy, 0)).x) + input[i] + input[1100u + i] + guarded[8u + i];
}

// A view of one mip of a texture (DescriptorSet::set with View{mip}) reads that mip as its level 0: the entry gBase + gScale is read at (x, y) of an 8 x 4 block.
[numthreads(8, 4, 1)]
void main_mip(uint3 id : SV_DispatchThreadID)
{
    Texture2D<float> image = KAMATA_HEAP(Tex2DFloat, gBase + gScale);
    RWStructuredBuffer<uint> output = KAMATA_HEAP(RwStructUint, gBase + 2u);
    output[id.y * 8u + id.x] = asuint(image.Load(int3(id.xy, 0)));
}
