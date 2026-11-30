// Shared by the screen pass's C++ and its HLSL: what the pass binds. Macros only, so both languages can include it.
#pragma once
// The descriptor set: the pass's own picture, a copy of it made during the draw, then the images it was made with.
#define SCREEN_SLOT_PICTURE 0       // entry 0: Texture2D<float4>, the picture of the screen (RGBA8)
#define SCREEN_SLOT_DRAWN 1      // entry 1: Texture2D<float4>, the copy of the picture as drawn so far (`kDrawnScreenImage`)
#define SCREEN_SLOT_IMAGE 2         // entry 2 + i: Texture2D<float4>, image i (RGBA8, straight alpha)
#define SCREEN_NO_IMAGE 0xFFFFFFFFu // GpuQuad::image: no picture, the corner colours alone

// GpuQuad::flags
#define SCREEN_FLAG_LINEAR 1u       // the picture is read with the bilinear filter (else the nearest texel)
#define SCREEN_FLAG_REPEAT 2u       // the picture repeats (else it is held at its edges)
#define SCREEN_FLAG_MULTIPLY 4u     // the primitive multiplies what is under it by its alpha
