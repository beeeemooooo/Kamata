// Shared by the ray-tracing module's C++ and its HLSL: where the ray-traced world is in its descriptor set (a set of its own, per frame unit: the scene's set and shader are not touched), the rows of its tables
// and the views the debug pass draws. Macros only, so both languages can include it.
#pragma once

// The ray-tracing set: the top-level structure of the frame, the scene's vertex and index buffers as raw buffers, the geometry rows, the frame's instance table and (the debug pass's) its picture.
#define RT_SLOT_TLAS 0       // RaytracingAccelerationStructure: this frame's instances
#define RT_SLOT_VERTICES 1   // ByteAddressBuffer: the scene's vertices (SceneVertex, RT_VERTEX_BYTES each, the position first)
#define RT_SLOT_INDICES 2    // ByteAddressBuffer: the scene's indices (32 bits, relative to a mesh's first vertex)
#define RT_SLOT_ROWS 3       // StructuredBuffer<RtRowGpu>: one row per geometry of a variant; a hit reads row (CommittedInstanceID() + CommittedGeometryIndex())
#define RT_SLOT_INFO 4       // StructuredBuffer<RtInfoGpu>: one per instance of the frame, by CommittedInstanceIndex()
#define RT_SLOT_DEBUG 5      // RWTexture2D<float4>: the debug view's picture (set by the debug pass only)
#define RT_SLOT_LIGHTS 6     // StructuredBuffer<RtLightGpu>: the frame's local lights (K9 RT2 part 2; `RtLight`, RT_LIGHT_BYTES each, kRtMaxLights of them)
#define RT_SLOT_SHADE 7      // StructuredBuffer<RtShadeGpu>: one per instance of the frame (RT3: the lit constants of its hit and its table colours), by CommittedInstanceIndex()
#define RT_SLOT_MATERIAL_MAP 8   // StructuredBuffer<uint>: a material to the one the frame draws it as (the animated chains); a hit reads its row's material through it
#define RT_SET_SIZE 9
#define RT_SHADE_BYTES 128
#define RT_LIGHT_BYTES 48

#define RT_VERTEX_BYTES 60
// A geometry row (RtRowGpu): int baseVertex, uint firstIndex (in the scene's index buffer: the mesh's first plus the range's), uint material, uint mesh.
#define RT_ROW_BYTES 16
// An instance's info (RtInfoGpu): uint kind (RtKind: course 0, car 1, prop 2, scenery 3), uint object, uint part, uint firstRow.
#define RT_INFO_BYTES 16
// The instance mask bits are `1 << kind` (rtMaskOf).

// The debug view's modes.
#define RT_VIEW_DISTANCE 0   // the distance to the first hit
#define RT_VIEW_INSTANCE 1   // the kind and object of the instance hit
#define RT_VIEW_MATERIAL 2   // the material of the geometry hit (a row of the table)
