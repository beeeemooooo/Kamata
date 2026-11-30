// Shared by the logo pass's C++ and its HLSL: what the pass binds. Macros only, so both languages can include it.
#pragma once
// The descriptor set: the logo's two pictures (the field being drawn and the one before it), then the file's images.
#define LOGO_SLOT_PICTURE 0       // entry 0 and 1: Texture2D<float4>, a picture of the logo (RGBA8)
#define LOGO_SLOT_IMAGE 2         // entry 2 + i: Texture2D<float4>, image i of the logo file (RGBA8, straight alpha)
#define LOGO_NO_IMAGE 0xFFFFFFFFu // GpuPrim::image: no texture, the colour alone

// The glow's rule (docs/behaviour/render-logo.md 2, D505), stated once for `foldGlow` (plan/logo_glow.h) and logo_glow.hlsl.
#define LOGO_ALPHA_SHIFT 7        // the game's alpha is a fraction of 0x80: `LOGO_ALPHA_ONE` is one
#define LOGO_ALPHA_ONE 128
#define LOGO_GLOW_COPIES 9
// The nine copies' offsets in field pixels, x then y, in the game's order (the GS stream's: x from +1 to -1 and, within each, y from +1 to -1). The order is part of the result: every copy rounds.
#define LOGO_GLOW_OFFSETS {1, 1, 1, 0, 1, -1, 0, 1, 0, 0, 0, -1, -1, 1, -1, 0, -1, -1}

#define LOGO_KIND_RECT 0u         // an axis-aligned rectangle (p0 to p1)
#define LOGO_KIND_TRIANGLE 1u     // the triangle p0, p1 and (uv.x, uv.y)

#define LOGO_FIELD_CENTRE_X 320.0 // the middle of the field the projection counts from (`kLogoWidth` / 2)
#define LOGO_FIELD_CENTRE_Y 112.0 // (`kLogoHeight` / 2)
#define LOGO_MODEL_ROOT_WORDS 16      // the model's root constants, in 32-bit words (logo_model_draw.cpp checks it)
#define LOGO_MODEL_VERTEX_BYTES 24    // one vertex of the model's buffer: a position and a normal
