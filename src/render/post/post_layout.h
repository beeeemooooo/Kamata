// Shared by the post passes' C++ and their HLSL: where things are in each pass's descriptor set. Macros only, so both languages can include it.
#pragma once

// The temporal resolve's set: the frame's scene targets, then the two history textures (the resolve reads one and writes the other).
#define TAA_SLOT_COLOUR 0    // Texture2D<float4>: the jittered scene colour
#define TAA_SLOT_DEPTH 1     // Texture2D<float>: depth, reversed-Z (the nearest is the largest)
#define TAA_SLOT_MOTION 2    // Texture2D<float2>: from the surface now to where it was, in texture units
#define TAA_SLOT_REACTIVE 3  // Texture2D<float>: 1 where the surface blends
#define TAA_SLOT_HISTORY 4   // history texture i is entry TAA_SLOT_HISTORY + i

// The compose pass set: the two pictures it may be asked to compose, then the HUD.
#define COMPOSE_SLOT_PICTURE 0
#define COMPOSE_SLOT_HUD 2
// The compose pass's picture word: the low byte is which picture (0 or 1); the flag reads it left to right reversed (the rear mirror's view, parked: docs/status/k8/rear-mirror.md).
#define COMPOSE_PICTURE_MASK 0xFFu
#define COMPOSE_FLAG_MIRRORED 0x100u

// The depth of field's set: the scene colour (the pass grades and blurs it in place), the scene's depth, the picture on the original's grid and that grid blurred (dof_grid.h).
#define DOF_SLOT_COLOUR 0
#define DOF_SLOT_DEPTH 1
#define DOF_SLOT_GRID 2
#define DOF_SLOT_BLURRED 3
#define DOF_SLOT_COUNT 4

// The colour grade's set: the scene colour (read) and the scratch picture the graded colour is drawn into before it is copied back.
#define GRADE_SLOT_COLOUR 0
#define GRADE_SLOT_SCRATCH 1

// The overlay's set: the premultiplied picture drawn over the scene colour.
#define OVERLAY_SLOT_PICTURE 0
