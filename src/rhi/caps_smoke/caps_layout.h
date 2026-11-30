// Shared by the capability smoke test's C++ and its HLSL: descriptor-set slots and sizes. Macros only, so both languages can
// include it.
#pragma once

#define CAPS_TEX_COUNT 3          // textures of the scene test, entries 0 .. 2 of its set
#define CAPS_INSTANCE_INDEX 3     // StructuredBuffer<InstanceData>
#define CAPS_SET_SIZE 4

#define CAPS_RT_W 64              // the scene test's targets
#define CAPS_RT_H 64
#define CAPS_TEX_SIZE 8           // each texture has CAPS_TEX_MIPS mips: 8, 4, 2
#define CAPS_TEX_MIPS 3

// The indirect-draw test: CAPS_IND_TEX_COUNT textures at entries 0 .. 63 and the per-draw data after them, in one set.
#define CAPS_IND_TEX_COUNT 64
#define CAPS_DRAWDATA_INDEX 64    // StructuredBuffer<DrawData>
#define CAPS_IND_SET_SIZE 65

// The ray test's own set.
#define CAPS_TLAS_INDEX 0         // top-level acceleration structure
#define CAPS_HIT_INDEX 1          // RWStructuredBuffer<uint> of ray results
#define CAPS_RAY_SET_SIZE 2

#define CAPS_IND_RT_W 640         // the indirect-draw test's target
#define CAPS_IND_RT_H 480
#define CAPS_CELL 32              // 20 x 15 = 300 cells
#define CAPS_COLS 20
#define CAPS_ROWS 15
#define CAPS_IND_TEX_SIZE 8

#define CAPS_GRID 64              // ray grid, CAPS_GRID x CAPS_GRID rays
#define CAPS_NO_HIT 0xFFFFFFFFu
#define CAPS_GROUND_ID 100
