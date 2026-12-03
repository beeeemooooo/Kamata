// Kamata (not from Fukami). How a shader reaches the shader-visible descriptor heap at Shader Model 6.5, which has no
// `ResourceDescriptorHeap[i]`: unbounded arrays, one per view type, in the register spaces of rhi/heap_spaces.h, bound by the one
// descriptor table every root signature ends with (rhi/d3d12/d3d12_layout.cpp). Entry i of every array is heap entry i.
//
//   Texture2D<float4> t = KAMATA_HEAP(Tex2DFloat4, gHeapBase + slot);
//   KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(index))   // where the index differs between the lanes of a wave
//
// The element types of the built-in arrays are below. A structured buffer of a struct the shader declares needs its array
// declared after the struct: KAMATA_HEAP_DECLARE_STRUCTURED(MaterialGpu) (the struct must be one of the names of heap_spaces.h),
// KAMATA_HEAP_DECLARE_RW_STRUCTURED(RtProbeGpu) for the read-write one.
#ifndef RHI_HEAP_HLSLI
#define RHI_HEAP_HLSLI

#include "rhi/heap_spaces.h"

#define KAMATA_HEAP_SPACE_TOKEN_(n) space##n
#define KAMATA_HEAP_SPACE_TOKEN(n) KAMATA_HEAP_SPACE_TOKEN_(n)

#define KAMATA_HEAP_SRV_ARRAY(TYPE, Name) TYPE gHeap_##Name[] : register(t0, KAMATA_HEAP_SPACE_TOKEN(KAMATA_HEAP_SPACE_##Name))
#define KAMATA_HEAP_UAV_ARRAY(TYPE, Name) TYPE gHeap_##Name[] : register(u0, KAMATA_HEAP_SPACE_TOKEN(KAMATA_HEAP_SPACE_##Name))

#define KAMATA_HEAP(Name, index) gHeap_##Name[index]

KAMATA_HEAP_SRV_ARRAY(Texture2D<float4>, Tex2DFloat4);
KAMATA_HEAP_SRV_ARRAY(Texture2D<float>, Tex2DFloat);
KAMATA_HEAP_SRV_ARRAY(Texture2D<float2>, Tex2DFloat2);
KAMATA_HEAP_SRV_ARRAY(ByteAddressBuffer, ByteBuffer);
KAMATA_HEAP_SRV_ARRAY(RaytracingAccelerationStructure, Tlas);
KAMATA_HEAP_SRV_ARRAY(StructuredBuffer<uint>, StructUint);
KAMATA_HEAP_SRV_ARRAY(StructuredBuffer<uint4>, StructUint4);
KAMATA_HEAP_SRV_ARRAY(StructuredBuffer<float>, StructFloat);
KAMATA_HEAP_SRV_ARRAY(StructuredBuffer<float4>, StructFloat4);
KAMATA_HEAP_UAV_ARRAY(RWTexture2D<float4>, RwTex2DFloat4);
KAMATA_HEAP_UAV_ARRAY(RWByteAddressBuffer, RwByteBuffer);
KAMATA_HEAP_UAV_ARRAY(RWStructuredBuffer<uint>, RwStructUint);

#define KAMATA_HEAP_DECLARE_STRUCTURED(T) KAMATA_HEAP_SRV_ARRAY(StructuredBuffer<T>, T)
#define KAMATA_HEAP_DECLARE_RW_STRUCTURED(T) KAMATA_HEAP_UAV_ARRAY(RWStructuredBuffer<T>, Rw##T)

#endif
