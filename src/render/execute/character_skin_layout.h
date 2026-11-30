// Shared by the character skin pass's C++ and its HLSL (character_skin.hlsl): where things are in the pass's descriptor set and how big its records are. Macros only, so both languages can include it.
#pragma once
#include "render/execute/execute_layout.h"   // CHARACTER_VERTEX_BYTES: a slot of the table is 40 bytes, here and in the scene shader

#define SKIN_SET_POSITIONS 0   // static: ByteAddressBuffer, two words a vertex (x and y as 16 bits each, then z)
#define SKIN_SET_NORMALS 1     // static: the same, the normals' integers (over 4096)
#define SKIN_SET_WEIGHTS 2     // static: a word a vertex, four bytes
#define SKIN_SET_RUNS 3        // static: five words a run: begin, count, bones 0 and 1, bones 2 and 3, flags (1 skinned, 2 weighted)
#define SKIN_SET_JOBS 4        // per tick: SKIN_JOB_WORDS words a job (`PackedJob` of the pass)
#define SKIN_SET_MATRICES 5    // per tick: 16 floats a matrix (rows of a `core::Mat4`): four sets of 64 bones' (skin, light, environment, flattened), then the light's rows
#define SKIN_SET_GROUPS 6      // per tick: two words a thread group: (job, first vertex)
#define SKIN_SET_TABLE 7       // the tick's table (RWByteAddressBuffer): CHARACTER_VERTEX_BYTES a slot (`render::CharacterVertexGpu`)
#define SKIN_SET_COUNT 8

#define SKIN_JOB_WORDS 24
#define SKIN_GROUP_SIZE 64       // the vertices of a thread group
#define SKIN_MAX_JOBS 64         // parts a tick holds (the 44 parts and the shadow, with room)
#define SKIN_MAX_GROUPS 2048     // thread groups a tick holds (vertices over SKIN_GROUP_SIZE, a part at a time)
#define SKIN_MATRIX_COUNT 257    // 4 sets of 64 bones and the light's rows
