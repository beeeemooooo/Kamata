// Shared by the HUD pass's C++ and its HLSL: what the pass binds. Macros only, so both languages can include it.
#pragma once
#define HUDPASS_SLOT_TEXTURE 0     // descriptor set entry i: Texture2D<float4>, the picture of the HUD's sheet i (RGBA8, straight alpha)

#define HUDPASS_LAYER_HEIGHT 448.0
#define HUDPASS_SHOWN_ROWS 480.0   // the 640-wide screen is shown 4:3: a layer of width w is w / 480 of the target's height wide (equal to `kLayer2dShownRows`: checked in hud_pass.cpp)
#define HUDPASS_MAX_BOX_TAPS 8     // the resample's most source pixels per output pixel along an axis (equal to `kMaxBoxTaps`: checked in hud_pass.cpp)
#define HUDPASS_NO_TEXTURE 0xFFFFFFFFu
#define HUDPASS_FILTER_POINT 1u    // GpuQuad::filter and GpuTriangle::filter: 0 linear, 1 point
#define HUDPASS_FLOATS_PER_QUAD 20 // a GpuQuad is 20 floats: x, y, width, height, u0, v0, u1, v1, angle, pivotX, pivotY, texture (as a uint), colour (4), filter (as a uint), the alpha test's reference (a float, negative: no test), two of padding
#define HUDPASS_FLOATS_PER_TRIANGLE 28 // a GpuTriangle is 28 floats: x0, y0, x1, y1, x2, y2, the colour (4) of each corner, u0, v0, u1, v1, u2, v2, texture and filter (as uints), two of padding
