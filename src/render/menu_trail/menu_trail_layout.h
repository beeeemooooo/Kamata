// Shared by the course card trail pass's C++ and its HLSL. Macros only, so both languages can include it.
#pragma once
#define TRAIL_SLOT_BUFFER 0        // descriptor set entries 0 to 3: Texture2D<float4>, the buffers A0, A1, B0, B1 (RGBA8)
#define TRAIL_BUFFERS 4
#define TRAIL_ALPHA_SHIFT 7        // the GS's alpha is a fraction of 0x80
#define TRAIL_ALPHA_ONE 128.0
#define TRAIL_Z_ONE 16777216.0     // a GS z (24 bits) as the depth target's value: z / 2^24, exact in a 32-bit float
#define TRAIL_FLOATS_PER_TRIANGLE 24   // a GpuTrailTriangle: for each of three corners x, y (the game screen's 640 x 448), the depth (z / 2^24), a spare float, then red, green, blue and alpha (0 to 1; the alpha the GS's over 0x80)
