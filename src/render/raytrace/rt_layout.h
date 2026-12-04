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
#define RT_SLOT_LIGHTS 6     // StructuredBuffer<RtLightGpu>: the frame's local lights (K9 RT2 part 2; `RtLight`, RT_LIGHT_BYTES each, kRtMaxCarLights of them)
#define RT_SLOT_SHADE 7      // StructuredBuffer<RtShadeGpu>: one per instance of the frame (RT3: the lit constants of its hit and its table colours), by CommittedInstanceIndex()
#define RT_SLOT_MATERIAL_MAP 8   // StructuredBuffer<uint>: a material to the one the frame draws it as (the animated chains); a hit reads its row's material through it
#define RT_SLOT_LIGHT 9      // ByteAddressBuffer: the course's baked light (RT lighting, L2b; RT_LIGHT_STREAM_BYTES a vertex: the side +normal, then -normal), read by a reflection ray that hits the course; set after the bake
#define RT_SLOT_FACTORS 10   // StructuredBuffer<float>: the albedo factor of each material (0: the course pipeline does not draw it), with the baked light
// RT lighting L3 (objects): the lamp grid and the materials' bounce albedo kept from the bake (`setObjectLight`), the probe pass's direction table, the probes (one per transform of the frame that a lit object draw uses; a
// read view and a write view of the unit's buffer) and the list of transforms to probe.
#define RT_SLOT_LAMP_CELLS 11     // StructuredBuffer<uint>: the lamp grid's cell starts
#define RT_SLOT_LAMP_INDEX 12     // StructuredBuffer<uint>: the lamps of each cell
#define RT_SLOT_LAMP_DATA 13      // StructuredBuffer<float4>: two a lamp: (position, range), (colour times the exposure, 0)
#define RT_SLOT_BOUNCE_ALBEDO 14  // StructuredBuffer<float4>: by material, the texture's mean colour times its class factor
#define RT_SLOT_PROBE_TABLE 15    // StructuredBuffer<float4>: three a probe ray (RtProbeRay's table): the direction, the weights of faces 0 to 3, of faces 4 and 5
#define RT_SLOT_PROBES 16         // StructuredBuffer<RtProbeGpu>: by transform index, what the probe pass wrote this frame
#define RT_SLOT_PROBES_UAV 17     // RWStructuredBuffer<RtProbeGpu>: the same buffer, written by the probe pass
#define RT_SLOT_PROBE_LIST 18     // StructuredBuffer<uint>: the transform indices to probe this frame
#define RT_SLOT_LIGHT_TARGET 19   // Texture2D<float4>: the scene pass's fourth target, the light the albedo was multiplied by (RT lighting L4; set by the dynamic light's pass)
#define RT_SLOT_TUNNEL 20         // StructuredBuffer<float>: the course's vertices' tunnel weights (RT lighting, tunnels; set after the bake). A read past its end is 0 (a car's or a prop's probe hits no vertex of a tunnel: open)
#define RT_SET_SIZE 21
#define RT_OBJECT_SUN_BIAS 3.0                // the object shader's sun ray: its start along the geometric normal, and per unit of distance from the camera (`kRtObjectSunBias`, `kRtObjectSunBiasPerDistance`: executor.cpp checks them)
#define RT_OBJECT_SUN_BIAS_PER_DISTANCE 0.0005
// RT lighting L4 (rt_dynamic_light.hlsli; executor.cpp checks each against rt_lighting_values.h): the cars' lights and the lamps' shadows from objects, evaluated in the scene's pixel shaders.
#define RT_CAR_LIGHTS_PER_PIXEL 2
#define RT_CAR_LIGHT_MIN_WEIGHT 0.02
#define RT_CAR_LIGHT_CLEARANCE 24.0
#define RT_CAR_LIGHT_BIAS 1.5
#define RT_CAR_LIGHT_BIAS_PER_DISTANCE 0.0005
#define RT_LIGHT_MIN_FACING 0.05
#define RT_CAR_PAINT_KNEE 0.70               // a car's lit paint and its reflection keep their colour and are held below a ceiling by a soft shoulder, and the reflection's weight at grazing angles stops at a ceiling (`kRtCarPaintKnee` ... `kRtCarFresnelCeiling`: executor.cpp checks them)
#define RT_CAR_PAINT_CEILING 0.82
#define RT_CAR_REFLECTION_KNEE 0.30
#define RT_CAR_REFLECTION_CEILING 0.40
#define RT_CAR_FRESNEL_CEILING 0.70
#define RT_CAR_PROBE_OPEN_SCALE 0.80         // a car's probe light in the open (`kRtCarProbeOpenScale`; 1 in a tunnel)
#define RT_LAMP_SHADOW_LAMPS 2
#define RT_LAMP_SHADOW_MIN_WEIGHT 0.06
#define RT_LAMP_CLEARANCE 24.0
#define RT_PROBE_BYTES 112      // RtProbeGpu: float4 cube[6] (the faces +x, -x, +y, -y, +z, -z), uint4 lamps (the nearest lamps' indices, 0xFFFFFFFF: none)

// The load-time bake's own descriptor set (RT lighting, rt_bake.cpp and rt_bake.hlsl): the lamp grid, the output stream, the first pass's light, the materials' bounce albedo and the emitter grid.
#define RT_BAKE_SLOT_CELL_START 0
#define RT_BAKE_SLOT_LAMP_OF_CELL 1
#define RT_BAKE_SLOT_LAMP_DATA 2
#define RT_BAKE_SLOT_OUTPUT 3
#define RT_BAKE_SLOT_FIRST 4
#define RT_BAKE_SLOT_ALBEDO 5
#define RT_BAKE_SLOT_EMIT_CELLS 6
#define RT_BAKE_SLOT_EMIT_OF_CELL 7
#define RT_BAKE_SLOT_EMIT_DATA 8
#define RT_BAKE_SLOT_TUNNEL 9
#define RT_BAKE_SET_SIZE 10
#define RT_SHADE_BYTES 128
#define RT_LIGHT_BYTES 48

#define RT_VERTEX_BYTES 60
#define RT_LIGHT_STREAM_BYTES 24   // RT lighting (L2a): the baked light a vertex holds, two float3 (the side +normal, then -normal)
// A geometry row (RtRowGpu): int baseVertex, uint firstIndex (in the scene's index buffer: the mesh's first plus the range's), uint material, uint mesh.
#define RT_ROW_BYTES 16
// An instance's info (RtInfoGpu): uint kind (RtKind: course 0, car 1, prop 2, scenery 3), uint object, uint part, uint firstRow.
#define RT_INFO_BYTES 16
// The instance mask bits are `1 << kind` (rtMaskOf).

// The debug view's modes.
#define RT_VIEW_DISTANCE 0   // the distance to the first hit
#define RT_VIEW_INSTANCE 1   // the kind and object of the instance hit
#define RT_VIEW_MATERIAL 2   // the material of the geometry hit (a row of the table)
#define RT_VIEW_CLASS 3      // the material class of the geometry hit (RT M4: a palette per material, read from a buffer of the debug pass's own)
