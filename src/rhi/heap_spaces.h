// Kamata (not from Fukami). The register spaces of the descriptor heap's views, shared by HLSL (rhi/shaders/rhi_heap.hlsli) and C++
// (the root signature of rhi/d3d12/d3d12_layout.cpp). Preprocessor only, so both languages read the one list.
//
// Shader Model 6.5 has no `ResourceDescriptorHeap[i]`. A shader reaches the shader-visible heap by index through unbounded
// descriptor arrays instead, one array per view type, each in its own register space, all bound by the one descriptor table that
// every root signature ends with, and that starts at the heap's first descriptor. The arrays alias one another (index `i` of every
// array is heap entry `i`), so a descriptor set's base index means the same thing to every type. Space 0 stays the root
// parameters' and the static samplers'.
//
// To add a view type: give it the next free space here, add it to one of the two lists, declare its array in rhi_heap.hlsli (or,
// for a structured buffer of a shader's own struct, with KAMATA_HEAP_DECLARE_STRUCTURED after the struct). The root signature
// follows from the lists.
#pragma once

// ---- SRV spaces (t0 in the space) ------------------------------------------------------------------------------------------------
#define KAMATA_HEAP_SPACE_Tex2DFloat4 1          // Texture2D<float4>
#define KAMATA_HEAP_SPACE_Tex2DFloat 2           // Texture2D<float>
#define KAMATA_HEAP_SPACE_Tex2DFloat2 3          // Texture2D<float2>
#define KAMATA_HEAP_SPACE_ByteBuffer 4           // ByteAddressBuffer
#define KAMATA_HEAP_SPACE_Tlas 5                 // RaytracingAccelerationStructure
#define KAMATA_HEAP_SPACE_StructUint 6           // StructuredBuffer<uint>
#define KAMATA_HEAP_SPACE_StructUint4 7          // StructuredBuffer<uint4>
#define KAMATA_HEAP_SPACE_StructFloat 8          // StructuredBuffer<float>
#define KAMATA_HEAP_SPACE_StructFloat4 9         // StructuredBuffer<float4>
// StructuredBuffer<T> of a struct the shader declares (the name is the struct's). RtProbeGpu, RtLightGpu and RwRtProbeGpu (24) are used by shaders of the
// main branch only: kept here so the numbers are the same on both lines of the code.
#define KAMATA_HEAP_SPACE_MaterialGpu 10
#define KAMATA_HEAP_SPACE_RtRowGpu 11
#define KAMATA_HEAP_SPACE_LitGpu 12
#define KAMATA_HEAP_SPACE_RtProbeGpu 13
#define KAMATA_HEAP_SPACE_TransformGpu 14
#define KAMATA_HEAP_SPACE_CharacterVertexGpu 15
#define KAMATA_HEAP_SPACE_InstanceData 16
#define KAMATA_HEAP_SPACE_RtInfoGpu 17
#define KAMATA_HEAP_SPACE_RtLightGpu 18
#define KAMATA_HEAP_SPACE_RtShadeGpu 19
#define KAMATA_HEAP_SPACE_DrawData 20
#define KAMATA_HEAP_SPACE_RtLight 25             // rt_lights.hlsl's own `Light` struct (numbered after the UAV spaces; not on main)

// ---- UAV spaces (u0 in the space) ------------------------------------------------------------------------------------------------
#define KAMATA_HEAP_SPACE_RwTex2DFloat4 21       // RWTexture2D<float4>
#define KAMATA_HEAP_SPACE_RwByteBuffer 22        // RWByteAddressBuffer
#define KAMATA_HEAP_SPACE_RwStructUint 23        // RWStructuredBuffer<uint>
#define KAMATA_HEAP_SPACE_RwRtProbeGpu 24        // RWStructuredBuffer<RtProbeGpu>

// The lists the root signature is built from: X(Name) for each space, its number being KAMATA_HEAP_SPACE_##Name.
#define KAMATA_HEAP_SRV_SPACES(X)                                                                                                   \
    X(Tex2DFloat4) X(Tex2DFloat) X(Tex2DFloat2) X(ByteBuffer) X(Tlas) X(StructUint) X(StructUint4) X(StructFloat) X(StructFloat4)  \
    X(MaterialGpu) X(RtRowGpu) X(LitGpu) X(RtProbeGpu) X(TransformGpu) X(CharacterVertexGpu) X(InstanceData) X(RtInfoGpu)         \
    X(RtLightGpu) X(RtShadeGpu) X(DrawData) X(RtLight)
#define KAMATA_HEAP_UAV_SPACES(X) X(RwTex2DFloat4) X(RwByteBuffer) X(RwStructUint) X(RwRtProbeGpu)
